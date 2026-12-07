// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerTerrainController.h"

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

DEFINE_LOG_CATEGORY_STATIC(LogTerTerrain, Log, All);

namespace TerTerrain
{
	static TArray<FVector2D> Outline(const USplineComponent* S)
	{
		TArray<FVector2D> P;
		if (!S) return P;
		const int32 N = S->GetNumberOfSplinePoints();
		for (int32 i = 0; i < N; ++i)
		{
			const FVector W = S->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
			P.Add(FVector2D(W.X, W.Y));
		}
		return P;
	}

	static bool Inside(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		bool bIn = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
		{
			if ((P[i].Y > Q.Y) != (P[j].Y > Q.Y) && Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y + 1e-9) + P[i].X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	static double EdgeDistance(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
		{
			const FVector2D A = P[j], B = P[i], AB = B - A;
			const double L2 = AB.SizeSquared();
			const double T = L2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / L2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Q, A + AB * T));
		}
		return Best;
	}

	static double Smooth(double T) { T = FMath::Clamp(T, 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }

	/** Pointer if valid and still ours, else the spline with this tag, else the one with this name. */
	static USplineComponent* FindArea(const AActor* Owner, USplineComponent* Ptr, FName Tag, const TCHAR* Name)
	{
		if (IsValid(Ptr) && Ptr->GetOwner() == Owner) return Ptr;
		TArray<USplineComponent*> Splines;
		Owner->GetComponents<USplineComponent>(Splines);
		for (USplineComponent* S : Splines) { if (IsValid(S) && S->ComponentHasTag(Tag)) return S; }
		for (USplineComponent* S : Splines) { if (IsValid(S) && S->GetName() == Name) return S; }
		return nullptr;
	}
}

const FName ATerTerrainController::AffectedTag(TEXT("Affected"));
const FName ATerTerrainController::PlateauTag(TEXT("Plateau"));

ATerTerrainController::ATerTerrainController()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	AffectedArea = CreateDefaultSubobject<USplineComponent>(TEXT("AffectedArea"));
	AffectedArea->SetupAttachment(Root);
	AffectedArea->SetClosedLoop(true);
	AffectedArea->ComponentTags.Add(AffectedTag);
	PlateauArea = CreateDefaultSubobject<USplineComponent>(TEXT("PlateauArea"));
	PlateauArea->SetupAttachment(Root);
	PlateauArea->SetClosedLoop(true);
	PlateauArea->ComponentTags.Add(PlateauTag);
#if WITH_EDITORONLY_DATA
	AffectedArea->EditorUnselectedSplineSegmentColor = FLinearColor(0.2f, 0.6f, 1.f);
	PlateauArea->EditorUnselectedSplineSegmentColor = FLinearColor(1.f, 0.5f, 0.1f);
#endif
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif
}

float ATerTerrainController::GetRuleHeight(FVector2D Q) const
{
	const TArray<FVector2D> Plateau = TerTerrain::Outline(TerTerrain::FindArea(this, PlateauArea, PlateauTag, TEXT("PlateauArea")));
	const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(SlopeDirectionYaw)), FMath::Sin(FMath::DegreesToRadians(SlopeDirectionYaw)));
	const double Slope = FMath::Clamp(GradePercent * 0.01 * FVector2D::DotProduct(Q - SlopeOrigin, Dir), 0.0, (double)PlateauHeight);
	double H = Slope;
	if (Plateau.Num() >= 3)
	{
		const bool bIn = TerTerrain::Inside(Plateau, Q);
		const double D = TerTerrain::EdgeDistance(Plateau, Q);
		// Signed blend across the plateau edge: 1 well inside, 0 well outside.
		const double S = PlateauEdgeSoftness > 0 ? TerTerrain::Smooth(0.5 + (bIn ? D : -D) / (2.0 * PlateauEdgeSoftness)) : (bIn ? 1.0 : 0.0);
		H = FMath::Lerp(Slope, (double)PlateauHeight, S);
	}
	return BaseHeight + (float)H;
}

void ATerTerrainController::SetAreaPoints(bool bPlateau, const TArray<FVector2D>& WorldPoints)
{
	USplineComponent* S = GetArea(bPlateau);
	if (!S) return;
	Modify();
	S->Modify();
	S->ClearSplinePoints(false);
	const FTransform& T = S->GetComponentTransform();
	for (const FVector2D& P : WorldPoints)
	{
		S->AddSplinePoint(FVector(P.X, P.Y, T.GetLocation().Z), ESplineCoordinateSpace::World, false);
	}
	for (int32 i = 0; i < S->GetNumberOfSplinePoints(); ++i)
	{
		S->SetSplinePointType(i, ESplinePointType::Linear, false);
	}
	S->SetClosedLoop(true, false);
	S->UpdateSpline();
	S->bSplineHasBeenEdited = true;
}

USplineComponent* ATerTerrainController::GetArea(bool bPlateau)
{
	USplineComponent* S = bPlateau ? TerTerrain::FindArea(this, PlateauArea, PlateauTag, TEXT("PlateauArea"))
	                               : TerTerrain::FindArea(this, AffectedArea, AffectedTag, TEXT("AffectedArea"));
	if (S)
	{
		const FName Tag = bPlateau ? PlateauTag : AffectedTag;
		if (!S->ComponentHasTag(Tag)) S->ComponentTags.Add(Tag);
		(bPlateau ? PlateauArea : AffectedArea) = S;   // repair a lost pointer
	}
	return S;
}

void ATerTerrainController::PostLoad()
{
	Super::PostLoad();
	GetArea(false);
	GetArea(true);
}

void ATerTerrainController::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
#if WITH_EDITOR
	if (!ChangedHandle.IsValid() && GIsEditor && !HasAnyFlags(RF_ClassDefaultObject) && GetWorld() && !GetWorld()->IsGameWorld())
	{
		ChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddUObject(this, &ATerTerrainController::OnObjectChanged);
	}
#endif
}

void ATerTerrainController::UnregisterAllComponents(bool bForReregister)
{
#if WITH_EDITOR
	if (!bForReregister)
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(ChangedHandle);
		ChangedHandle.Reset();
		FTSTicker::GetCoreTicker().RemoveTicker(ApplyTicker);
		ApplyTicker.Reset();
	}
#endif
	Super::UnregisterAllComponents(bForReregister);
}

#if WITH_EDITOR
void ATerTerrainController::OnObjectChanged(UObject* Object, FPropertyChangedEvent& Event)
{
	if (!bAutoApplyOnAreaEdit || Event.ChangeType == EPropertyChangeType::Interactive || !IsValid(this)) return;
	const USplineComponent* S = Cast<USplineComponent>(Object);
	if (!S || S->GetOwner() != this) return;
	// Debounce: apply once the edits have settled for a moment.
	FTSTicker::GetCoreTicker().RemoveTicker(ApplyTicker);
	TWeakObjectPtr<ATerTerrainController> Weak(this);
	ApplyTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float)
	{
		if (ATerTerrainController* Self = Weak.Get())
		{
			Self->ApplyTicker.Reset();
			Self->Apply();
		}
		return false;
	}), 0.75f);
}
#endif

void ATerTerrainController::Apply() { WriteLayer(false); }
void ATerTerrainController::Clear() { WriteLayer(true); }

void ATerTerrainController::WriteLayer(bool bClear)
{
#if WITH_EDITOR
	ALandscape* L = Landscape;
	if (!L)
	{
		for (TActorIterator<ALandscape> It(GetWorld()); It; ++It) { L = *It; break; }
	}
	ULandscapeInfo* Info = L ? L->GetLandscapeInfo() : nullptr;
	if (!Info)
	{
		UE_LOG(LogTerTerrain, Warning, TEXT("No landscape to edit."));
		return;
	}
	int32 LayerIndex = L->GetLayerIndex(EditLayerName);
	if (LayerIndex == INDEX_NONE)
	{
		if (bClear) return;
		LayerIndex = L->CreateLayer(EditLayerName);
		if (LayerIndex == INDEX_NONE)
		{
			UE_LOG(LogTerTerrain, Warning, TEXT("Could not create edit layer %s."), *EditLayerName.ToString());
			return;
		}
	}
	const ULandscapeEditLayerBase* Layer = L->GetEditLayerConst(LayerIndex);
	const FGuid LayerGuid = Layer->GetGuid();

	int32 X1, Y1, X2, Y2;
	if (!Info->GetLandscapeExtent(X1, Y1, X2, Y2)) return;
	const int32 W = X2 - X1 + 1, H = Y2 - Y1 + 1;

	// Height of everything below this layer: the merged result minus this layer's current contribution.
	TArray<uint16> Merged, Mine;
	Merged.SetNumZeroed(W * H);
	Mine.SetNumZeroed(W * H);
	{
		FLandscapeEditDataInterface Read(Info);
		int32 a = X1, b = Y1, c = X2, d = Y2;
		Read.GetHeightData(a, b, c, d, Merged.GetData(), 0);
		Read.SetEditLayer(LayerGuid);
		a = X1; b = Y1; c = X2; d = Y2;
		Read.GetHeightData(a, b, c, d, Mine.GetData(), 0);
	}
	const FTransform LT = L->ActorToWorld();
	const double ZScale = LANDSCAPE_ZSCALE * LT.GetScale3D().Z;   // cm per height unit
	const double Mid = (double)LandscapeDataAccess::MidValue;

	const TArray<FVector2D> Area = TerTerrain::Outline(GetArea(false));
	if (!bClear && Area.Num() < 3)
	{
		// Never flatten the whole layer to zero because the outline went missing.
		UE_LOG(LogTerTerrain, Warning, TEXT("%s: AffectedArea has %d point(s); nothing applied. Draw or restore the area first."), *GetActorNameOrLabel(), Area.Num());
		return;
	}
	TArray<uint16> Out;
	Out.SetNumUninitialized(W * H);
	int32 Touched = 0;
	ParallelFor(H, [&](int32 Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			const int32 I = Row * W + Col;
			double Delta = 0.0;
			if (!bClear && Area.Num() >= 3)
			{
				const FVector World = LT.TransformPosition(FVector(X1 + Col, Y1 + Row, 0));
				const FVector2D Q(World.X, World.Y);
				const bool bIn = TerTerrain::Inside(Area, Q);
				double Wt = bIn ? 1.0 : (FalloffDistance > 0 ? TerTerrain::Smooth(1.0 - TerTerrain::EdgeDistance(Area, Q) / FalloffDistance) : 0.0);
				if (Wt > 0.0)
				{
					// Below = merged minus this layer's present delta (in height units around Mid).
					const double BelowUnits = (double)Merged[I] - ((double)Mine[I] - Mid);
					const double BelowZ = LT.GetLocation().Z + (BelowUnits - Mid) * ZScale;
					const double Target = GetRuleHeight(Q);
					Delta = Wt * (Target - BelowZ) / ZScale;
				}
			}
			Out[I] = (uint16)FMath::Clamp(FMath::RoundToInt(Mid + Delta), 0, 65535);
		}
	});
	for (int32 i = 0; i < Out.Num(); ++i) { if (Out[i] != (uint16)Mid) ++Touched; }

	{
		const FScopedTransaction Transaction(FText::FromString(bClear ? TEXT("Clear terrain controller") : TEXT("Apply terrain controller")));
		L->Modify();
		FScopedSetLandscapeEditingLayer Scope(L, LayerGuid);
		FLandscapeEditDataInterface Edit(Info);
		Edit.SetEditLayer(LayerGuid);
		int32 a = X1, b = Y1, c = X2, d = Y2;
		Edit.SetHeightData(a, b, c, d, Out.GetData(), 0, /*InCalcNormals=*/true);
		Edit.Flush();
	}
	L->ForceLayersFullUpdate();
	UE_LOG(LogTerTerrain, Log, TEXT("%s layer %s: %d of %d vertices offset."), bClear ? TEXT("Cleared") : TEXT("Applied"), *EditLayerName.ToString(), Touched, W * H);
#endif
}
