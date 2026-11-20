#include "World/Event/TerEventArenaBarrier.h"

#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Physics/TerPhysics.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

ATerEventArenaBarrier::ATerEventArenaBarrier()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bStartActive = false;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);
	Spline->SetMobility(EComponentMobility::Static);
	Spline->SetCanEverAffectNavigation(false);
	Spline->bInputSplinePointsToConstructionScript = true;
}

void ATerEventArenaBarrier::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	for (USplineMeshComponent* Segment : WallSegments)
	{
		if (IsValid(Segment))
		{
			Segment->DestroyComponent();
		}
	}
	WallSegments.Reset();

	const bool bActive = HasActorBegunPlay() ? IsEventActive_Implementation() : bStartActive;
	if (!SegmentMesh || WallHeight <= 0.0f)
	{
		ApplyBarrierState(bActive);
		return;
	}

	const FBox MeshBounds = SegmentMesh->GetBoundingBox();
	const double MeshHeight = MeshBounds.GetSize().Z;
	if (MeshHeight <= UE_SMALL_NUMBER)
	{
		ApplyBarrierState(bActive);
		return;
	}

	const FVector2D CrossScale(1.0, WallHeight / MeshHeight);
	const FVector2D CrossOffset(-MeshBounds.GetCenter().Y, -MeshBounds.Min.Z * CrossScale.Y);
	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	const int32 SegmentCount = Spline->IsClosedLoop() ? PointCount : FMath::Max(0, PointCount - 1);
	if (PointCount >= 2)
	{
		WallSegments.Reserve(SegmentCount);
		for (int32 Index = 0; Index < SegmentCount; ++Index)
		{
			const int32 EndIndex = (Index + 1) % PointCount;
			USplineMeshComponent* Segment = NewObject<USplineMeshComponent>(this, NAME_None, RF_Transactional);
			Segment->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Segment->SetupAttachment(Spline);
			Segment->SetMobility(Spline->Mobility);
			Segment->SetCanEverAffectNavigation(false);
			Segment->SetGenerateOverlapEvents(false);
			// The wall only blocks movement; it must not bake or cast shadows while hidden or shown.
			Segment->CastShadow = false;
			Segment->bCastStaticShadow = false;
			Segment->bCastDynamicShadow = false;
			Segment->bAffectDynamicIndirectLighting = false;
			Segment->bAffectDistanceFieldLighting = false;
			Segment->SetStaticMesh(SegmentMesh);
			Segment->SetForwardAxis(ESplineMeshAxis::X, false);

			// A segment follows its start point's interpolation. Linear and Constant ignore stored tangents.
			const FVector StartLocation = Spline->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::Local);
			const FVector EndLocation = Spline->GetLocationAtSplinePoint(EndIndex, ESplineCoordinateSpace::Local);
			const ESplinePointType::Type StartType = Spline->GetSplinePointType(Index);
			const bool bStraight = StartType == ESplinePointType::Linear || StartType == ESplinePointType::Constant;
			const FVector StartTangent = bStraight
				? EndLocation - StartLocation
				: Spline->GetLeaveTangentAtSplinePoint(Index, ESplineCoordinateSpace::Local);
			const FVector EndTangent = bStraight
				? EndLocation - StartLocation
				: Spline->GetArriveTangentAtSplinePoint(EndIndex, ESplineCoordinateSpace::Local);
			Segment->SetStartAndEnd(StartLocation, StartTangent, EndLocation, EndTangent, false);
			Segment->SetStartScale(CrossScale, false);
			Segment->SetEndScale(CrossScale, false);
			Segment->SetStartOffset(CrossOffset, false);
			Segment->SetEndOffset(CrossOffset, false);
			Segment->SetCollisionProfileName(TerCollisionProfile::ArenaBarrier);
			Segment->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			Segment->SetHiddenInGame(!bActive);
			if (WallMaterial)
			{
				for (int32 MaterialIndex = 0; MaterialIndex < Segment->GetNumMaterials(); ++MaterialIndex)
				{
					Segment->SetMaterial(MaterialIndex, WallMaterial);
				}
			}

			WallSegments.Add(Segment);
			Segment->RegisterComponent();
		}
	}

	ApplyBarrierState(bActive);
}

void ATerEventArenaBarrier::OnEventActiveChanged_Implementation(bool bActive, bool bImmediate)
{
	Super::OnEventActiveChanged_Implementation(bActive, bImmediate);
	ApplyBarrierState(bActive);
}

void ATerEventArenaBarrier::ApplyBarrierState(bool bActive)
{
	for (USplineMeshComponent* Segment : WallSegments)
	{
		if (IsValid(Segment))
		{
			Segment->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			Segment->SetHiddenInGame(!bActive);
		}
	}

	SetActorTickEnabled(bActive);
}

void ATerEventArenaBarrier::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !PlayerPositionCollection)
	{
		return;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	APlayerController* Player = GameInstance ? GameInstance->GetFirstLocalPlayerController(World) : nullptr;
	const APawn* PlayerPawn = Player ? Player->GetPawn() : nullptr;
	if (!IsValid(PlayerPawn))
	{
		return;
	}

	if (UMaterialParameterCollectionInstance* CollectionInstance = World->GetParameterCollectionInstance(PlayerPositionCollection))
	{
		CollectionInstance->SetVectorParameterValue(PlayerPositionParameterName, FLinearColor(PlayerPawn->GetActorLocation()));
	}
}

#if WITH_EDITOR
EDataValidationResult ATerEventArenaBarrier::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (!SegmentMesh)
	{
		Context.AddError(NSLOCTEXT("TerEventArenaBarrier", "MissingMesh", "Arena Barrier requires a Segment Mesh."));
		Result = EDataValidationResult::Invalid;
	}
	if (!WallMaterial)
	{
		Context.AddError(NSLOCTEXT("TerEventArenaBarrier", "MissingMaterial", "Arena Barrier requires a Wall Material."));
		Result = EDataValidationResult::Invalid;
	}
	if (WallHeight <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerEventArenaBarrier", "InvalidHeight", "Arena Barrier Wall Height must be greater than zero."));
		Result = EDataValidationResult::Invalid;
	}

	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
