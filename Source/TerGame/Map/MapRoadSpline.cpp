// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/MapRoadSpline.h"

#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AMapRoadSpline::AMapRoadSpline()
{
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("RoadCenterline"));
	Spline->SetMobility(EComponentMobility::Static);
	SetRootComponent(Spline);
}

void AMapRoadSpline::Configure(const TArray<FVector>& Points, const TArray<float>& InWidths,
	const TArray<TObjectPtr<UStaticMesh>>& Meshes, int32 Seed)
{
	Widths = InWidths;
	RoadMeshes = Meshes;
	RandomSeed = Seed;
	Spline->ClearSplinePoints(false);
	for (const FVector& Point : Points)
	{
		Spline->AddSplinePoint(Point, ESplineCoordinateSpace::Local, false);
	}
	// Linear tangents keep extracted corners from overshooting into building footprints.
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Spline->UpdateSpline();
	RebuildRoad();
}

void AMapRoadSpline::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildRoad();
}

#if WITH_EDITOR
void AMapRoadSpline::PostEditUndo()
{
	Super::PostEditUndo();
	RebuildRoad();
}
#endif

void AMapRoadSpline::RebuildRoad()
{
	for (USplineMeshComponent* Segment : GeneratedSegments)
	{
		if (IsValid(Segment))
		{
			RemoveInstanceComponent(Segment);
			Segment->DestroyComponent();
		}
	}
	GeneratedSegments.Reset();
	// Remove only this actor's generated tiles. InstanceComponents serialize them for PIE/cooking.
	const FName TileTag(TEXT("MapRoad_GeneratedTiles"));
	TArray<UInstancedStaticMeshComponent*> PreviousTiles;
	GetComponents(PreviousTiles);
	for (UInstancedStaticMeshComponent* Tiles : PreviousTiles)
	{
		if (Tiles->ComponentHasTag(TileTag))
		{
			RemoveInstanceComponent(Tiles);
			Tiles->DestroyComponent();
		}
	}
	TArray<UStaticMesh*> ValidMeshes;
	for (UStaticMesh* Mesh : RoadMeshes)
	{
		if (Mesh && Mesh->GetBoundingBox().GetSize().X > 1.0 && Mesh->GetBoundingBox().GetSize().Y > 1.0)
		{
			ValidMeshes.Add(Mesh);
		}
	}
	if (ValidMeshes.IsEmpty()) { return; }
	TMap<UStaticMesh*, UInstancedStaticMeshComponent*> TileGroups;
	const double Length = Spline->GetSplineLength();
	if (Length < 1.0) { return; }
	auto WidthAt = [&](double Distance)
	{
		for (int32 I = 0; I + 1 < Spline->GetNumberOfSplinePoints(); ++I)
		{
			const double A = Spline->GetDistanceAlongSplineAtSplinePoint(I);
			const double B = Spline->GetDistanceAlongSplineAtSplinePoint(I + 1);
			if (Distance <= B || I + 2 == Spline->GetNumberOfSplinePoints())
			{
				const float WA = Widths.IsValidIndex(I) ? FMath::Max(1.f, Widths[I]) : 400.f;
				const float WB = Widths.IsValidIndex(I+1) ? FMath::Max(1.f, Widths[I+1]) : WA;
				return FMath::Lerp(static_cast<double>(WA), static_cast<double>(WB), FMath::Clamp((Distance-A)/FMath::Max(1.,B-A),0.,1.));
			}
		}
		return 400.;
	};
	const FVector ReferenceSize = ValidMeshes[0]->GetBoundingBox().GetSize();
	const double TileLength = FMath::Max(100., ReferenceSize.X * WidthAt(Length*0.5) / ReferenceSize.Y);
	int32 Count = FMath::Max(1, FMath::RoundToInt(Length / TileLength));
	if (Spline->GetLocationAtDistanceAlongSpline(0, ESplineCoordinateSpace::Local).Equals(
		Spline->GetLocationAtDistanceAlongSpline(Length, ESplineCoordinateSpace::Local), 1.0)) { Count = FMath::Max(3, Count); }
	for (int32 Tile = 0; Tile < Count; ++Tile)
	{
			const double D0 = Length*Tile/Count, D1 = Length*(Tile+1)/Count;
			const FVector A = Spline->GetLocationAtDistanceAlongSpline(D0, ESplineCoordinateSpace::Local);
			const FVector B = Spline->GetLocationAtDistanceAlongSpline(D1, ESplineCoordinateSpace::Local);
			const FVector Delta = B-A;
			if (Delta.Length() < 1.) { continue; }
			const FVector StartDirection = Spline->GetDirectionAtDistanceAlongSpline(D0+0.01, ESplineCoordinateSpace::Local);
			const FVector EndDirection = Spline->GetDirectionAtDistanceAlongSpline(D1-0.01, ESplineCoordinateSpace::Local);
			const bool bCurve = ValidMeshes.Num() > 1 && FVector::DotProduct(StartDirection, EndDirection) < FMath::Cos(FMath::DegreesToRadians(15.));
			// 1 = straight, 2 = curved. Junction meshes are emitted separately by the PCG node.
			UStaticMesh* Mesh = ValidMeshes[bCurve ? 1 : 0];
			const FBox Bounds = Mesh->GetBoundingBox();
			UInstancedStaticMeshComponent*& Group = TileGroups.FindOrAdd(Mesh);
			if (!Group)
			{
				Group = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
				Group->SetMobility(EComponentMobility::Static);
				Group->SetupAttachment(Spline);
				Group->SetStaticMesh(Mesh);
				Group->SetCollisionProfileName(TEXT("BlockAll"));
				Group->ComponentTags.Add(TileTag);
				AddInstanceComponent(Group);
				Group->RegisterComponent();
			}
			const double WidthScale = WidthAt((D0+D1)*0.5) / Bounds.GetSize().Y;
			const FVector Scale(Delta.Length() / Bounds.GetSize().X, WidthScale, FMath::Min(1.,WidthScale));
			FRotator Facing = Delta.Rotation();
			if (bCurve && FVector::CrossProduct(StartDirection, EndDirection).Z < 0.) { Facing.Yaw += 180.; }
			const FQuat Rotation = Facing.Quaternion();
			const FVector Pivot(Bounds.GetCenter().X, Bounds.GetCenter().Y, 0.0);
			const FVector Center = Spline->GetLocationAtDistanceAlongSpline((D0+D1)*0.5, ESplineCoordinateSpace::Local);
			Group->AddInstance(FTransform(Rotation, Center - Rotation.RotateVector(Pivot * Scale), Scale));
	}
}
