// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerDetailZone.h"

#include "Components/SplineComponent.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeDataAccess.h"
#if WITH_EDITOR
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "ScopedTransaction.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTerDetail, Log, All);

namespace TerDetail
{
	static double Smooth(double T) { T = FMath::Clamp(T, 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }

	static ALandscape* FindLandscape(UWorld* World)
	{
		for (TActorIterator<ALandscape> It(World); It; ++It) { return *It; }
		return nullptr;
	}

#if WITH_EDITOR
	/** Landscape + layer + vertex rect for a world XY region. Returns false if nothing to do. */
	struct FRegion
	{
		ALandscape* L = nullptr;
		ULandscapeInfo* Info = nullptr;
		FGuid LayerGuid;
		int32 X1 = 0, Y1 = 0, X2 = -1, Y2 = -1;
		int32 W() const { return X2 - X1 + 1; }
		int32 H() const { return Y2 - Y1 + 1; }
	};

	static bool MakeRegion(UWorld* World, FName LayerName, const FBox2D& Region, bool bCreateLayer, FRegion& Out)
	{
		Out.L = FindLandscape(World);
		Out.Info = Out.L ? Out.L->GetLandscapeInfo() : nullptr;
		if (!Out.Info) return false;
		int32 LayerIndex = Out.L->GetLayerIndex(LayerName);
		if (LayerIndex == INDEX_NONE)
		{
			if (!bCreateLayer) return false;
			LayerIndex = Out.L->CreateLayer(LayerName);
			if (LayerIndex == INDEX_NONE) return false;
		}
		Out.LayerGuid = Out.L->GetEditLayerConst(LayerIndex)->GetGuid();
		int32 EX1, EY1, EX2, EY2;
		if (!Out.Info->GetLandscapeExtent(EX1, EY1, EX2, EY2)) return false;
		Out.X1 = EX1; Out.Y1 = EY1; Out.X2 = EX2; Out.Y2 = EY2;
		if (Region.bIsValid)
		{
			const FTransform LT = Out.L->ActorToWorld();
			const FVector A = LT.InverseTransformPosition(FVector(Region.Min.X, Region.Min.Y, 0));
			const FVector B = LT.InverseTransformPosition(FVector(Region.Max.X, Region.Max.Y, 0));
			Out.X1 = FMath::Max(EX1, FMath::FloorToInt(FMath::Min(A.X, B.X)) - 1);
			Out.Y1 = FMath::Max(EY1, FMath::FloorToInt(FMath::Min(A.Y, B.Y)) - 1);
			Out.X2 = FMath::Min(EX2, FMath::CeilToInt(FMath::Max(A.X, B.X)) + 1);
			Out.Y2 = FMath::Min(EY2, FMath::CeilToInt(FMath::Max(A.Y, B.Y)) + 1);
		}
		return Out.X2 >= Out.X1 && Out.Y2 >= Out.Y1;
	}

	/** Height (world Z) of everything below the detail zone layer, for each vertex of the region. */
	static void ReadBelow(const FRegion& R, TArray<double>& BelowZ, TArray<bool>& Valid)
	{
		const int32 N = R.W() * R.H();
		TArray<uint16> Merged, Mine;
		Merged.SetNumZeroed(N);
		Mine.SetNumZeroed(N);
		FLandscapeEditDataInterface Read(R.Info);
		int32 a = R.X1, b = R.Y1, c = R.X2, d = R.Y2;
		Read.GetHeightData(a, b, c, d, Merged.GetData(), 0);
		Read.SetEditLayer(R.LayerGuid);
		a = R.X1; b = R.Y1; c = R.X2; d = R.Y2;
		Read.GetHeightData(a, b, c, d, Mine.GetData(), 0);
		const FTransform LT = R.L->ActorToWorld();
		const double ZScale = LANDSCAPE_ZSCALE * LT.GetScale3D().Z;
		const double Mid = (double)LandscapeDataAccess::MidValue;
		BelowZ.SetNumUninitialized(N);
		Valid.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
		{
			Valid[i] = Merged[i] != 0;
			const double BelowUnits = (double)Merged[i] - ((double)Mine[i] - Mid);
			BelowZ[i] = LT.GetLocation().Z + (BelowUnits - Mid) * ZScale;
		}
	}
#endif
}

ATerDetailZone::ATerDetailZone()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Area = CreateDefaultSubobject<USplineComponent>(TEXT("Area"));
	Area->SetupAttachment(Root);
	Area->SetClosedLoop(true);
#if WITH_EDITORONLY_DATA
	Area->EditorUnselectedSplineSegmentColor = FLinearColor(1.f, 0.15f, 0.1f);
	Area->bShouldVisualizeScale = false;
#endif
	Tags.Add(TEXT("DetailZone"));
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;   // the zone graphs and the terrain need every zone, wherever the camera is
#endif
}

void ATerDetailZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!IsValid(Area) || Area->GetOwner() != this)
	{
		// The PCG mode tools can swap the spline component on cancel; take the one named "Area" back.
		Area = nullptr;
		TArray<USplineComponent*> Splines;
		GetComponents<USplineComponent>(Splines);
		for (USplineComponent* S : Splines) { if (IsValid(S) && S->GetName() == TEXT("Area")) { Area = S; break; } }
	}
	if (!Area) return;
	const int32 N = 16;
	Area->ClearSplinePoints(false);
	for (int32 i = 0; i < N; ++i)
	{
		const double A = 2.0 * PI * i / N;
		Area->AddSplinePoint(FVector(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, 0.0), ESplineCoordinateSpace::Local, false);
	}
	// Tangent length for a circle from N cubic segments.
	const double T = 4.0 * Radius * FMath::Tan(PI / (2.0 * N));
	for (int32 i = 0; i < N; ++i)
	{
		const double A = 2.0 * PI * i / N;
		const FVector Tan(-FMath::Sin(A) * T, FMath::Cos(A) * T, 0.0);
		Area->SetTangentsAtSplinePoint(i, Tan, Tan, ESplineCoordinateSpace::Local, false);
	}
	Area->SetClosedLoop(true, false);
	Area->UpdateSpline();
}

FBox2D ATerDetailZone::InfluenceBox() const
{
	const FVector C = GetActorLocation();
	const double E = Radius + EdgeFalloff + 200.0;
	return FBox2D(FVector2D(C.X - E, C.Y - E), FVector2D(C.X + E, C.Y + E));
}

void ATerDetailZone::ApplyTerrain() { UpdateTerrainAround(); }

void ATerDetailZone::RebuildAllZones()
{
	WriteRegion(GetWorld(), EditLayerName, FBox2D(ForceInit), nullptr);
}

void ATerDetailZone::UpdateTerrainAround()
{
	FBox2D Box = InfluenceBox();
	if (LastMax.X > LastMin.X)
	{
		Box += FBox2D(LastMin, LastMax);
	}
	WriteRegion(GetWorld(), EditLayerName, Box, bRemoving ? this : nullptr);
	const FBox2D Now = InfluenceBox();
	LastMin = bRemoving ? FVector2D::ZeroVector : Now.Min;
	LastMax = bRemoving ? FVector2D::ZeroVector : Now.Max;
}

void ATerDetailZone::SnapToGround()
{
#if WITH_EDITOR
	TerDetail::FRegion R;
	const FVector C = GetActorLocation();
	const FBox2D Box(FVector2D(C.X - Radius, C.Y - Radius), FVector2D(C.X + Radius, C.Y + Radius));
	if (!TerDetail::MakeRegion(GetWorld(), EditLayerName, Box, /*bCreateLayer=*/true, R)) return;
	TArray<double> BelowZ; TArray<bool> Valid;
	TerDetail::ReadBelow(R, BelowZ, Valid);
	const FTransform LT = R.L->ActorToWorld();
	double Sum = 0; int32 Cnt = 0;
	for (int32 Row = 0; Row < R.H(); ++Row)
	{
		for (int32 Col = 0; Col < R.W(); ++Col)
		{
			const int32 I = Row * R.W() + Col;
			const FVector P = LT.TransformPosition(FVector(R.X1 + Col, R.Y1 + Row, 0));
			if (Valid[I] && FVector2D::Distance(FVector2D(P.X, P.Y), FVector2D(C.X, C.Y)) <= Radius) { Sum += BelowZ[I]; ++Cnt; }
		}
	}
	if (Cnt == 0)
	{
		if (bAutoUpdateTerrain) UpdateTerrainAround();
		return;
	}
	const FScopedTransaction Transaction(FText::FromString(TEXT("Snap detail zone to ground")));
	Modify();
	SetActorLocation(FVector(C.X, C.Y, Sum / Cnt - HeightOffset));
	if (bAutoUpdateTerrain) UpdateTerrainAround();
#endif
}

void ATerDetailZone::WriteRegion(UWorld* World, FName LayerName, const FBox2D& Region, const ATerDetailZone* Ignore)
{
#if WITH_EDITOR
	if (!World) return;
	struct FZone { FVector2D C; double Z, R, F; };
	TArray<FZone> Zones;
	for (TActorIterator<ATerDetailZone> It(World); It; ++It)
	{
		const ATerDetailZone* Z = *It;
		if (Z == Ignore || !IsValid(Z) || !Z->bFlattenTerrain || Z->EditLayerName != LayerName) continue;
		const FVector L = Z->GetActorLocation();
		Zones.Add({ FVector2D(L.X, L.Y), L.Z + Z->HeightOffset, Z->Radius, Z->EdgeFalloff });
	}
	TerDetail::FRegion R;
	if (!TerDetail::MakeRegion(World, LayerName, Region, /*bCreateLayer=*/Zones.Num() > 0, R)) return;

	TArray<double> BelowZ; TArray<bool> Valid;
	TerDetail::ReadBelow(R, BelowZ, Valid);
	const FTransform LT = R.L->ActorToWorld();
	const double ZScale = LANDSCAPE_ZSCALE * LT.GetScale3D().Z;
	const double Mid = (double)LandscapeDataAccess::MidValue;
	const int32 W = R.W(), H = R.H();
	TArray<uint16> Out;
	Out.SetNumUninitialized(W * H);
	ParallelFor(H, [&](int32 Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			const int32 I = Row * W + Col;
			double Delta = 0.0;
			if (Valid[I])
			{
				const FVector P = LT.TransformPosition(FVector(R.X1 + Col, R.Y1 + Row, 0));
				const FVector2D Q(P.X, P.Y);
				double BestW = 0.0, Target = 0.0;
				for (const FZone& Z : Zones)
				{
					const double D = FVector2D::Distance(Q, Z.C);
					const double Wt = D <= Z.R ? 1.0 : (Z.F > 0 ? TerDetail::Smooth(1.0 - (D - Z.R) / Z.F) : 0.0);
					if (Wt > BestW) { BestW = Wt; Target = Z.Z; }
				}
				if (BestW > 0.0) Delta = BestW * (Target - BelowZ[I]) / ZScale;
			}
			Out[I] = (uint16)FMath::Clamp(FMath::RoundToInt(Mid + Delta), 0, 65535);
		}
	});
	{
		const FScopedTransaction Transaction(FText::FromString(TEXT("Update detail zone terrain")));
		R.L->Modify();
		FScopedSetLandscapeEditingLayer Scope(R.L, R.LayerGuid);
		FLandscapeEditDataInterface Edit(R.Info);
		Edit.SetEditLayer(R.LayerGuid);
		int32 a = R.X1, b = R.Y1, c = R.X2, d = R.Y2;
		Edit.SetHeightData(a, b, c, d, Out.GetData(), 0, /*InCalcNormals=*/true);
		Edit.Flush();
	}
	R.L->ForceLayersFullUpdate();
	UE_LOG(LogTerDetail, Log, TEXT("Detail zone layer %s: rewrote %dx%d vertices for %d zone(s)."), *LayerName.ToString(), W, H, Zones.Num());
#endif
}

#if WITH_EDITOR
void ATerDetailZone::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	if (bFinished && bAutoUpdateTerrain && !HasAnyFlags(RF_ClassDefaultObject) && GetWorld() && !GetWorld()->IsGameWorld())
	{
		if (bSnapToGroundOnMove && bFlattenTerrain)
		{
			SnapToGround();   // also rewrites the terrain
		}
		else
		{
			UpdateTerrainAround();
		}
	}
}

void ATerDetailZone::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.ChangeType == EPropertyChangeType::Interactive) return;
	const FName N = Event.GetPropertyName();
	if (bAutoUpdateTerrain && (N == GET_MEMBER_NAME_CHECKED(ATerDetailZone, Radius) || N == GET_MEMBER_NAME_CHECKED(ATerDetailZone, EdgeFalloff)
		|| N == GET_MEMBER_NAME_CHECKED(ATerDetailZone, HeightOffset) || N == GET_MEMBER_NAME_CHECKED(ATerDetailZone, bFlattenTerrain)))
	{
		UpdateTerrainAround();
	}
}

void ATerDetailZone::Destroyed()
{
	UWorld* World = GetWorld();
	if (World && !World->IsGameWorld() && bAutoUpdateTerrain && !HasAnyFlags(RF_ClassDefaultObject) && LastMax.X > LastMin.X)
	{
		bRemoving = true;
		UpdateTerrainAround();
	}
	Super::Destroyed();
}
#endif
