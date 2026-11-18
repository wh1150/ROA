#include "Interaction/TerInteractionPlacement.h"

#include "Character/TerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/CharacterMovementComponent.h"

bool TerInteractionPlacement::ProjectApproachFloor(const AActor* Target, const FTransform& LocalTransform,
	float ReferenceHeight, float TraceAbove, float TraceBelow, ECollisionChannel Channel,
	const AActor* Interactor, FTransform& OutFloor, TConstArrayView<AActor*> IgnoredActors)
{
	if (!IsValid(Target) || !Target->GetWorld() || LocalTransform.ContainsNaN()
		|| !FMath::IsFinite(ReferenceHeight) || !FMath::IsFinite(TraceAbove) || !FMath::IsFinite(TraceBelow))
	{
		return false;
	}

	FVector LocalLocation = LocalTransform.GetLocation();
	LocalLocation.Z = 0.0f;
	const FVector WorldLocation = Target->GetActorTransform().TransformPosition(LocalLocation);
	const FTransform WorldTransform = LocalTransform * Target->GetActorTransform();
	OutFloor = FTransform(FRotator(0.0f, WorldTransform.Rotator().Yaw, 0.0f),
		FVector(WorldLocation.X, WorldLocation.Y, ReferenceHeight));

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteractionApproachFloor), false, Interactor);
	if (Interactor)
	{
		TArray<AActor*> Attached;
		Interactor->GetAttachedActors(Attached, false, true);
		Params.AddIgnoredActors(Attached);
	}
	for (AActor* Actor : IgnoredActors)
	{
		Params.AddIgnoredActor(Actor);
	}
	const FVector Start(WorldLocation.X, WorldLocation.Y, ReferenceHeight + TraceAbove);
	const FVector End(WorldLocation.X, WorldLocation.Y, ReferenceHeight - TraceBelow);
	FHitResult Hit;
	if (!Target->GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Channel, Params) || Hit.bStartPenetrating)
	{
		return false;
	}
	OutFloor.SetLocation(FVector(WorldLocation.X, WorldLocation.Y, Hit.ImpactPoint.Z));
	return true;
}

bool TerInteractionPlacement::IsStandingPlacementClear(const ATerCharacter* Interactor, const FTransform& Transform,
	FString* OutFailureReason, TConstArrayView<AActor*> IgnoredActors)
{
	if (OutFailureReason)
	{
		OutFailureReason->Reset();
	}
	if (!IsValid(Interactor) || Transform.ContainsNaN())
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[InvalidStandingInput] invalid character or nonfinite transform");
		}
		return false;
	}

	const UCapsuleComponent* Capsule = Interactor->GetCapsuleComponent();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteractionStandingPlacement), false, Interactor);
	TArray<AActor*> Attached;
	Interactor->GetAttachedActors(Attached, false, true);
	Params.AddIgnoredActors(Attached);
	for (AActor* Actor : IgnoredActors)
	{
		Params.AddIgnoredActor(Actor);
	}
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		FMath::Max(1.0f, Capsule->GetScaledCapsuleRadius() - 2.0f),
		FMath::Max(1.0f, Capsule->GetScaledCapsuleHalfHeight() - 2.0f));
	UWorld* World = Interactor->GetWorld();
	if (World->OverlapBlockingTestByChannel(Transform.GetLocation(), Transform.GetRotation(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[StandingOverlap] standing capsule overlaps a blocker");
			TArray<FOverlapResult> Overlaps;
			World->OverlapMultiByChannel(Overlaps, Transform.GetLocation(), Transform.GetRotation(),
				Capsule->GetCollisionObjectType(), Shape, Params, Responses);
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (!Overlap.bBlockingHit)
				{
					continue;
				}
				const UPrimitiveComponent* Blocker = Overlap.GetComponent();
				*OutFailureReason += FString::Printf(TEXT("; Actor=%s Component=%s Profile=%s ObjectChannel=%d"),
					*GetPathNameSafe(Overlap.GetActor()), *GetNameSafe(Blocker),
					Blocker ? *Blocker->GetCollisionProfileName().ToString() : TEXT("None"),
					Blocker ? int32(Blocker->GetCollisionObjectType()) : INDEX_NONE);
			}
		}
		return false;
	}

	FHitResult Floor;
	const bool bHitFloor = World->SweepSingleByChannel(Floor, Transform.GetLocation(),
		Transform.GetLocation() - FVector(0.0f, 0.0f, 30.0f), Transform.GetRotation(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses);
	if (!bHitFloor)
	{
		if (OutFailureReason)
		{
			*OutFailureReason = FString::Printf(TEXT("[FloorMissing] capsule sweep Start=%s End=%s: no blocking floor within 30cm"),
				*Transform.GetLocation().ToString(), *(Transform.GetLocation() - FVector(0.0f, 0.0f, 30.0f)).ToString());
		}
		return false;
	}
	if (!Interactor->GetCharacterMovement()->IsWalkable(Floor))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = FString::Printf(TEXT("[FloorNotWalkable] Actor=%s Component=%s Impact=%s Normal=%s RequiredNormalZ=%.3f StartPenetrating=%d PenetrationDepth=%.3f Distance=%.3f"),
				*GetPathNameSafe(Floor.GetActor()), *GetNameSafe(Floor.GetComponent()), *Floor.ImpactPoint.ToString(),
				*Floor.ImpactNormal.ToString(), Interactor->GetCharacterMovement()->GetWalkableFloorZ(),
				int32(Floor.bStartPenetrating), Floor.PenetrationDepth, Floor.Distance);
		}
		return false;
	}
	return true;
}

