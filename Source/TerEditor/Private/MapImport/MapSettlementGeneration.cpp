// Copyright Epic Games, Inc. All Rights Reserved.
#include "MapImport/MapGenerater.h"

#include "Components/SceneComponent.h"
#include "Elements/PCGCreatePoints.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ImageCore.h"
#include "MapImport/MapRoadCenterlines.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "ScopedTransaction.h"

namespace MapSettlement
{
	struct FFootprint
	{
		TArray<FVector2D> Points;
		FBox2D Bounds{ForceInit};
	};

	bool Inside(const FVector2D P, const TArray<FVector2D>& Polygon)
	{
		bool Result = false;
		for (int32 I = 0, J = Polygon.Num() - 1; I < Polygon.Num(); J = I++)
		{
			const FVector2D A = Polygon[I], B = Polygon[J];
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X-A.X) * (P.Y-A.Y) / (B.Y-A.Y) + A.X)
			{
				Result = !Result;
			}
		}
		return Result;
	}

	bool LoadMeshes(const TArray<TSoftObjectPtr<UStaticMesh>>& References, TArray<TObjectPtr<UStaticMesh>>& Meshes)
	{
		for (const auto& Reference : References)
		{
			UStaticMesh* Mesh = Reference.LoadSynchronous();
			if (!Mesh || Mesh->GetBoundingBox().GetSize().GetMin() <= UE_SMALL_NUMBER) { return false; }
			Meshes.Add(Mesh);
		}
		return !Meshes.IsEmpty();
	}

	FTransform CenteredTransform(UStaticMesh* Mesh, const FVector2D Center, double Yaw, double Scale)
	{
		const FBox Bounds = Mesh->GetBoundingBox();
		const FQuat Rotation(FVector::UpVector, Yaw);
		const FVector Pivot(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
		return FTransform(Rotation, FVector(Center, 0) - Rotation.RotateVector(Pivot * Scale), FVector(Scale));
	}

	void AddBranch(UPCGGraph* Graph, AActor* Target, UStaticMesh* Mesh, const TArray<FPCGPoint>& Points)
	{
		if (Points.IsEmpty()) { return; }
		UPCGCreatePointsSettings* Input = nullptr;
		UPCGNode* InputNode = Graph->AddNodeOfType(Input);
		Input->PointsToCreate = Points;
		Input->CoordinateSpace = EPCGCoordinateSpace::World;
		UPCGStaticMeshSpawnerSettings* Spawn = nullptr;
		UPCGNode* SpawnNode = Graph->AddNodeOfType(Spawn);
		Spawn->TargetActor = Target;
		Spawn->bSynchronousLoad = true;
		Spawn->SetMeshSelectorType(UPCGMeshSelectorWeighted::StaticClass());
		auto* Selector = CastChecked<UPCGMeshSelectorWeighted>(Spawn->MeshSelectorParameters);
		Selector->MeshEntries.Add(FPCGMeshSelectorWeightedEntry(Mesh, 1));
		Selector->MeshEntries.Last().Descriptor.BodyInstance.SetCollisionProfileName(TEXT("BlockAll"));
		SpawnNode->UpdateAfterSettingsChangeDuringCreation();
		Graph->AddEdge(InputNode, PCGPinConstants::DefaultOutputLabel, SpawnNode, PCGPinConstants::DefaultInputLabel);
		Graph->AddEdge(SpawnNode, PCGPinConstants::DefaultOutputLabel, Graph->GetOutputNode(), PCGPinConstants::DefaultOutputLabel);
	}
}

void AMapGenerater::ClearSettlementPCG()
{
	if (!CanEditGeneratedMap()) { return; }
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ClearSettlement", "Clear Map Settlement PCG"));
	Modify();
	SettlementComponent->Modify();
	SettlementComponent->CleanupLocalImmediate(true);
	SettlementComponent->SetGraph(nullptr);
	SettlementGraph = nullptr;
	if (IsValid(SettlementTarget) && SettlementTarget->GetOwner() == this)
	{
		SettlementTarget->Modify();
		GetWorld()->DestroyActor(SettlementTarget);
	}
	SettlementTarget = nullptr;
	LastResult = TEXT("Settlement PCG instances and managed road actors were cleared.");
}

void AMapGenerater::GenerateSettlementPCG()
{
	using namespace MapSettlement;
	if (!CanEditGeneratedMap()) { return; }
	if (!HasAppliedScale() || ProcessedResult.ImageSize.X <= 0 || ProcessedResult.Polygons.IsEmpty())
	{
		LastResult = TEXT("Process Image and Apply Scale before generating settlement PCG."); return;
	}
	if (!FMath::IsFinite(MinimumRoadLengthMeters) || MinimumRoadLengthMeters < 0
		|| !FMath::IsFinite(RoadSurfaceHeight) || DetailsPerBuilding < 0 || DetailsPerBuilding > 20)
	{
		LastResult = TEXT("Use finite road settings and 0-20 details per building."); return;
	}
	TArray<TObjectPtr<UStaticMesh>> Slums, Details, Roads;
	if (!LoadMeshes(SlumMeshes, Slums) || (DetailsPerBuilding > 0 && !LoadMeshes(DetailMeshes, Details)) || !LoadMeshes(RoadMeshes, Roads))
	{
		LastResult = TEXT("Every configured mesh must exist and have nonzero bounds. Previous output was kept."); return;
	}
	FImage Image;
	if (!MaskTexture || !MaskTexture->Source.GetMipImage(Image, 0)
		|| FIntPoint(Image.SizeX, Image.SizeY) != ProcessedResult.ImageSize)
	{
		LastResult = TEXT("Mask source changed or cannot be read. Process Image again; previous output was kept."); return;
	}
	Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Image.SizeX * Image.SizeY);
	FMemory::Memcpy(Pixels.GetData(), Image.RawData.GetData(), Pixels.Num() * sizeof(FColor));
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "Settlement", "Generate Map Settlement PCG"));
	Modify();
	CapturePreviewEdits();
	const FVector2D ImageCenter(Image.SizeX * 0.5, Image.SizeY * 0.5);
	TArray<FFootprint> Footprints;
	TArray<TArray<FVector2D>> Holes;
	for (const FMapImagePolygon& Polygon : ProcessedResult.Polygons)
	{
		if (Polygon.Type != EMapImageRegionType::Building || Polygon.Points.Num() < 3) { continue; }
		FFootprint Footprint;
		for (const FVector2D P : Polygon.Points)
		{
			const FVector2D Local((ImageCenter.X-P.X) * WorldUnitsPerPixel, (P.Y-ImageCenter.Y) * WorldUnitsPerPixel);
			Footprint.Points.Add(Local); Footprint.Bounds += Local;
		}
		if (Polygon.bIsHole) { Holes.Add(MoveTemp(Footprint.Points)); }
		else { Footprints.Add(MoveTemp(Footprint)); }
	}
	FRandomStream Random(SettlementSeed);
	TArray<TArray<FPCGPoint>> SlumPoints, DetailPoints;
	SlumPoints.SetNum(Slums.Num()); DetailPoints.SetNum(Details.Num());
	int32 Buildings = 0, DetailCount = 0;
	for (const FFootprint& Footprint : Footprints)
	{
		const int32 MeshIndex = Random.RandRange(0, Slums.Num()-1);
		UStaticMesh* Mesh = Slums[MeshIndex];
		const FVector Size = Mesh->GetBoundingBox().GetSize();
		double BestScale = 0, BestYaw = 0;
		FVector2D BestCenter = Footprint.Bounds.GetCenter();
		// Fit an inscribed rectangle, rather than stretching an asset to a concave contour.
		for (int32 Edge = 0; Edge < Footprint.Points.Num(); ++Edge)
		{
			const FVector2D Direction = (Footprint.Points[(Edge+1)%Footprint.Points.Num()] - Footprint.Points[Edge]).GetSafeNormal();
			if (Direction.IsNearlyZero()) { continue; }
			const FVector2D Cross(-Direction.Y, Direction.X);
			for (int32 Turn = 0; Turn < 2; ++Turn)
			{
				const FVector2D U = Turn ? Cross : Direction, V(-U.Y, U.X);
				for (int32 Y = 1; Y <= 5; ++Y)
				{
					for (int32 X = 1; X <= 5; ++X)
					{
						const FVector2D Center = Footprint.Bounds.Min + Footprint.Bounds.GetSize() * FVector2D(X/6., Y/6.);
						if (!Inside(Center, Footprint.Points)) { continue; }
						double Low = BestScale, High = 2.0;
						for (int32 Step = 0; Step < 10 && High-Low > 0.001; ++Step)
						{
							const double Scale = (Low+High)*0.5;
							bool Fits = true;
							// Sample the full rectangle, including its interior, so recesses and holes remain clear.
							for (int32 SY = -2; SY <= 2 && Fits; ++SY)
							{
								for (int32 SX = -2; SX <= 2 && Fits; ++SX)
								{
									const FVector2D P = Center + U*(SX*0.25*Size.X*Scale) + V*(SY*0.25*Size.Y*Scale);
									Fits = Inside(P, Footprint.Points) && !Holes.ContainsByPredicate([&](const auto& Hole) { return Inside(P, Hole); });
								}
							}
							if (Fits) { Low = Scale; } else { High = Scale; }
						}
						if (Low > BestScale) { BestScale = Low; BestCenter = Center; BestYaw = FMath::Atan2(U.Y, U.X); }
					}
				}
			}
		}
		if (BestScale <= 0.001) { continue; }
		FPCGPoint& Point = SlumPoints[MeshIndex].Emplace_GetRef();
		Point.Transform = CenteredTransform(Mesh, BestCenter, BestYaw, BestScale * 0.98) * GetActorTransform();
		Point.Seed = Random.RandHelper(MAX_int32);
		++Buildings;
	}
	TArray<FBox2D> PlacedDetails;
	for (const FFootprint& Footprint : Footprints)
	{
		for (int32 Slot = 0; Slot < DetailsPerBuilding; ++Slot)
		{
			for (int32 Attempt = 0; Attempt < 30; ++Attempt)
			{
				const int32 MeshIndex = Random.RandRange(0, Details.Num()-1);
				UStaticMesh* Mesh = Details[MeshIndex];
				const double Radius = FVector2D(Mesh->GetBoundingBox().GetExtent()).Length();
				const int32 Edge = Random.RandRange(0, Footprint.Points.Num()-1);
				const FVector2D A = Footprint.Points[Edge], B = Footprint.Points[(Edge+1)%Footprint.Points.Num()];
				const FVector2D Along = (B-A).GetSafeNormal();
				FVector2D Out(-Along.Y, Along.X);
				const FVector2D OnEdge = FMath::Lerp(A, B, Random.FRandRange(0.1f,0.9f));
				if (Inside(OnEdge + Out, Footprint.Points)) { Out *= -1.; }
				const FVector2D Center = OnEdge + Out*(Radius + Random.FRandRange(100.f,400.f));
				const FBox2D Box(Center-FVector2D(Radius), Center+FVector2D(Radius));
				// Conservative bounds prevent details touching any building or each other.
				if (Footprints.ContainsByPredicate([&](const auto& Other) { return Box.Intersect(Other.Bounds); })
					|| PlacedDetails.ContainsByPredicate([&](const auto& Other) { return Box.Intersect(Other); })) { continue; }
				const int32 X0 = FMath::FloorToInt(ImageCenter.X - Box.Max.X / WorldUnitsPerPixel);
				const int32 X1 = FMath::CeilToInt(ImageCenter.X - Box.Min.X / WorldUnitsPerPixel);
				const int32 Y0 = FMath::FloorToInt(ImageCenter.Y - Box.Max.Y / WorldUnitsPerPixel);
				const int32 Y1 = FMath::CeilToInt(ImageCenter.Y - Box.Min.Y / WorldUnitsPerPixel);
				if (X0 < 0 || Y0 < 0 || X1 >= Image.SizeX || Y1 >= Image.SizeY) { continue; }
				bool RoadFree = true;
				for (int32 Y = Y0; Y <= Y1 && RoadFree; ++Y)
				{
					for (int32 X = X0; X <= X1; ++X)
					{
						const FColor P = Pixels[Y*Image.SizeX+X];
						if (P.A && P.G > P.R && P.G > P.B) { RoadFree = false; break; }
					}
				}
				if (!RoadFree) { continue; }
				FPCGPoint& Point = DetailPoints[MeshIndex].Emplace_GetRef();
				Point.Transform = CenteredTransform(Mesh, Center, Random.FRandRange(0.f, UE_TWO_PI), 1.) * GetActorTransform();
				Point.Seed = Random.RandHelper(MAX_int32);
				PlacedDetails.Add(Box); ++DetailCount;
				break;
			}
		}
	}
	TArray<FMapRoadPath> Paths = FMapRoadCenterlines::Extract(Pixels, ProcessedResult.ImageSize,
		WorldUnitsPerPixel, MinimumRoadLengthMeters * 100., RoadSurfaceHeight);
	if (Buildings == 0 && Paths.IsEmpty())
	{
		LastResult = TEXT("No fitting building footprints or road centerlines. Previous output was kept."); return;
	}
	ClearSettlementPCG();
	FActorSpawnParameters Params;
	Params.OverrideLevel = GetLevel(); Params.ObjectFlags = RF_Transactional; Params.Owner = this;
	SettlementTarget = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), GetActorTransform(), Params);
	if (!SettlementTarget) { LastResult = TEXT("Could not create runtime PCG instance container."); return; }
	SettlementTarget->SetActorLabel(GetActorLabel() + TEXT("_PCG_Instances"));
	SettlementTarget->Tags.Add(TEXT("MapGenerator_PCG_Instances"));
	USceneComponent* Root = NewObject<USceneComponent>(SettlementTarget, TEXT("SettlementRoot"), RF_Transactional);
	Root->SetMobility(EComponentMobility::Static);
	SettlementTarget->SetRootComponent(Root);
	SettlementTarget->AddInstanceComponent(Root);
	Root->RegisterComponent();
	SettlementTarget->SetActorTransform(GetActorTransform());
	SettlementGraph = NewObject<UPCGGraph>(this, NAME_None, RF_Transactional);
	for (int32 I = 0; I < Slums.Num(); ++I) { AddBranch(SettlementGraph, SettlementTarget, Slums[I], SlumPoints[I]); }
	for (int32 I = 0; I < Details.Num(); ++I) { AddBranch(SettlementGraph, SettlementTarget, Details[I], DetailPoints[I]); }
	UMapRoadPCGSettings* RoadSettings = nullptr;
	UPCGNode* RoadNode = SettlementGraph->AddNodeOfType(RoadSettings);
	RoadSettings->Roads = MoveTemp(Paths);
	RoadSettings->Meshes = Roads;
	RoadSettings->MapTransform = GetActorTransform();
	RoadSettings->RoadSeed = SettlementSeed;
	RoadNode->UpdateAfterSettingsChangeDuringCreation();
	SettlementGraph->AddEdge(RoadNode, PCGPinConstants::DefaultOutputLabel, SettlementGraph->GetOutputNode(), PCGPinConstants::DefaultOutputLabel);
	// Only this generator's tracked placeholders are replaced; source splines remain editable.
	ClearGeneratedBuildings();
	SettlementComponent->Modify();
	SettlementComponent->SetGraph(SettlementGraph);
	SettlementComponent->GenerateLocal(true);
	LastResult = FString::Printf(TEXT("PCG requested: %d slums, %d/%d details, %d road centerlines plus junctions. Seed %d."),
		Buildings, DetailCount, Footprints.Num()*DetailsPerBuilding, RoadSettings->Roads.Num(), SettlementSeed);
}
