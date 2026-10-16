// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerTransformFollowComponent.h"

#include "Components/ShapeComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"
#include "Physics/TerPhysics.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformFollowComponent)

namespace TerTransformFollowComponentPrivate
{
	// "Solid" means solid to the player character: things that block the Player channel and collide physically.
	// Triggers and sensors may block the channel by default, so IsSolidObstacle leaves out query-only shapes.
	constexpr ECollisionChannel ObstacleChannel = TerObjectType::Player;

	/** The follower counts as blocked when the world cancels more than this share of its pull. */
	constexpr float BlockedPullFraction = 0.5f;

	/** Damping multiplier once nothing pushes any more. */
	constexpr float ReleaseDampingScale = 4.0f;
}

UTerTransformFollowComponent::UTerTransformFollowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetComponentTickEnabled(false);
}

bool UTerTransformFollowComponent::ConfigureFollow(
	USceneComponent* InTargetComponent,
	const FName InTargetSocketName,
	const FTransform& InTargetTransform,
	const FTerTransformFollowSettings& InSettings)
{
	if (USceneComponent* PreviousTargetComponent = TargetComponent.Get())
	{
		RemoveTickPrerequisiteComponent(PreviousTargetComponent);
	}

	SetAbsolute(true, true, true);
	TargetComponent.Reset();
	TargetSocketName = NAME_None;
	TargetTransform = InTargetTransform;
	FollowSettings = InSettings;
	bHasReachedTarget = false;
	ResetAvoidanceState();
	if (!IsValid(InTargetComponent))
	{
		UE_LOG(LogTer, Warning, TEXT("TransformFollowComponent on '%s' requires a valid target component."), *GetNameSafe(GetOwner()));
		SetFollowEnabled(false);
		return false;
	}

	USceneComponent* EffectiveTargetComponent = InTargetComponent;
	if (!InTargetSocketName.IsNone() && InTargetComponent->DoesSocketExist(InTargetSocketName))
	{
		TargetSocketName = InTargetSocketName;
	}
	else
	{
		if (!InTargetSocketName.IsNone())
		{
			UE_LOG(LogTer, Warning,
				TEXT("TransformFollowComponent on '%s' could not find socket '%s' on '%s'; using the target actor root."),
				*GetNameSafe(GetOwner()), *InTargetSocketName.ToString(), *GetNameSafe(InTargetComponent));
		}
		if (const AActor* TargetOwner = InTargetComponent->GetOwner(); TargetOwner && TargetOwner->GetRootComponent())
		{
			EffectiveTargetComponent = TargetOwner->GetRootComponent();
		}
	}

	TargetComponent = EffectiveTargetComponent;
	AddTickPrerequisiteComponent(EffectiveTargetComponent);

	return true;
}

bool UTerTransformFollowComponent::SnapToTarget()
{
	FTransform TargetWorldTransform;
	if (!GetTargetWorldTransform(TargetWorldTransform))
	{
		return false;
	}

	if (IsAvoidanceRunning() && FollowSettings.Avoidance.bIncludeWorld)
	{
		TargetWorldTransform = GetReachableTarget(TargetWorldTransform);
	}
	SetWorldTransform(TargetWorldTransform);
	ResetAvoidanceState();
	NotifyTargetReached();
	return true;
}

void UTerTransformFollowComponent::SetFollowEnabled(const bool bEnabled)
{
	bFollowEnabled = bEnabled && TargetComponent.IsValid();
	if (!bFollowEnabled)
	{
		bHasReachedTarget = false;
	}
	SetComponentTickEnabled(CanTickFollow());
}

void UTerTransformFollowComponent::SetAvoidanceShape(UShapeComponent* InAvoidanceShape)
{
	AvoidanceShape = InAvoidanceShape;
	ResetAvoidanceState();
}

void UTerTransformFollowComponent::SetAvoidanceActive(const bool bActive)
{
	if (bAvoidanceActive != bActive)
	{
		bAvoidanceActive = bActive;
		// Pausing keeps the stuck-teleport guard, or a jump that pauses avoidance (for example while a unit carries the
		// weapon back) would re-arm it and repeat.
		AvoidanceVelocity = FVector::ZeroVector;
		StuckTime = 0.0f;
	}
}

void UTerTransformFollowComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	FTransform TargetWorldTransform;
	if (!bFollowEnabled || !GetTargetWorldTransform(TargetWorldTransform))
	{
		SetComponentTickEnabled(false);
		return;
	}

	const bool bAvoiding = IsAvoidanceRunning();
	if (bAvoiding && FollowSettings.Avoidance.bIncludeWorld)
	{
		TargetWorldTransform = GetReachableTarget(TargetWorldTransform);
	}

	const FVector CurrentLocation = GetComponentLocation();
	const FVector TargetLocation = TargetWorldTransform.GetLocation();
	if (FollowSettings.TeleportDistance > 0.0f &&
		FVector::DistSquared(CurrentLocation, TargetLocation) > FMath::Square(FollowSettings.TeleportDistance))
	{
		TeleportTo(TargetWorldTransform, TEXT("too far"));
		return;
	}

	SetWorldRotation(TargetWorldTransform.GetRotation());
	SetWorldScale3D(TargetWorldTransform.GetScale3D());
	FVector PullStep = FVector::ZeroVector;
	if (FVector::DistSquared(CurrentLocation, TargetLocation) > FMath::Square(FollowSettings.AcceptanceRadius))
	{
		PullStep = FMath::VInterpTo(CurrentLocation, TargetLocation, DeltaTime, FollowSettings.InterpolationSpeed) - CurrentLocation;
	}

	bool bStuck = false;
	const FVector Push = bAvoiding ? ComputeAvoidancePush(TargetLocation, DeltaTime, PullStep, bStuck) : FVector::ZeroVector;
	SetWorldLocation(CurrentLocation + PullStep);
	if (bAvoiding)
	{
		ApplyAvoidance(Push, bStuck, TargetWorldTransform, DeltaTime);
	}

	if (FVector::DistSquared(GetComponentLocation(), TargetLocation) <= FMath::Square(FollowSettings.AcceptanceRadius))
	{
		NotifyTargetReached();
	}
	else
	{
		bHasReachedTarget = false;
	}
}

bool UTerTransformFollowComponent::GetTargetWorldTransform(FTransform& OutTargetTransform) const
{
	const USceneComponent* Target = TargetComponent.Get();
	if (!IsValid(Target))
	{
		return false;
	}

	const FTransform ReferenceWorldTransform = TargetSocketName.IsNone()
		? Target->GetComponentTransform()
		: Target->GetSocketTransform(TargetSocketName, RTS_World);
	OutTargetTransform = TargetTransform * ReferenceWorldTransform;
	return true;
}

void UTerTransformFollowComponent::NotifyTargetReached()
{
	if (!bHasReachedTarget)
	{
		bHasReachedTarget = true;
		OnTargetReached.Broadcast();
	}
}

bool UTerTransformFollowComponent::CanTickFollow() const
{
	const UWorld* World = GetWorld();
	return bFollowEnabled && TargetComponent.IsValid() && (!World || World->GetNetMode() != NM_DedicatedServer);
}

bool UTerTransformFollowComponent::IsAvoidanceRunning() const
{
	return bAvoidanceActive && FollowSettings.Avoidance.bEnabled && AvoidanceShape.IsValid() && GetWorld();
}

FTransform UTerTransformFollowComponent::GetReachableTarget(const FTransform& TargetWorldTransform) const
{
	using namespace TerTransformFollowComponentPrivate;

	const UShapeComponent* Shape = AvoidanceShape.Get();
	const USceneComponent* Reference = TargetComponent.Get();
	const UWorld* World = GetWorld();
	if (!Shape || !Reference || !World)
	{
		return TargetWorldTransform;
	}

	// Sweep the shape as it would sit if this component stood at the reference point, then at the target.
	const FTransform ShapeRelative = Shape->GetComponentTransform().GetRelativeTransform(GetComponentTransform());
	FTransform StartTransform = TargetWorldTransform;
	StartTransform.SetLocation(TargetSocketName.IsNone()
		? Reference->GetComponentLocation()
		: Reference->GetSocketLocation(TargetSocketName));
	const FTransform ShapeStart = ShapeRelative * StartTransform;
	const FTransform ShapeEnd = ShapeRelative * TargetWorldTransform;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerFollowReachableTarget), false, Shape->GetOwner());
	Params.AddIgnoredActor(Reference->GetOwner());
	FHitResult Hit;
	for (int32 Sweep = 0; Sweep <= MaxSensorsSkipped; ++Sweep)
	{
		if (!World->SweepSingleByChannel(Hit, ShapeStart.GetLocation(), ShapeEnd.GetLocation(), ShapeEnd.GetRotation(),
			ObstacleChannel, Shape->GetCollisionShape(FollowSettings.Avoidance.Margin), Params) || !Hit.bBlockingHit)
		{
			return TargetWorldTransform;
		}
		if (!IsSolidObstacle(Hit.GetComponent()))
		{
			// A trigger or sensor ends the sweep without being in the way; look past it.
			Params.AddIgnoredComponent(Hit.GetComponent());
			continue;
		}
		// A sweep that already starts inside something cannot tell where free space is; the push handles that case.
		if (Hit.bStartPenetrating)
		{
			return TargetWorldTransform;
		}
		FTransform Reachable = TargetWorldTransform;
		Reachable.SetLocation(FMath::Lerp(StartTransform.GetLocation(), TargetWorldTransform.GetLocation(), Hit.Time));
		return Reachable;
	}
	return TargetWorldTransform;
}

bool UTerTransformFollowComponent::IsSpotClear(const FTransform& FollowerTransform) const
{
	using namespace TerTransformFollowComponentPrivate;

	const UShapeComponent* Shape = AvoidanceShape.Get();
	const UWorld* World = GetWorld();
	if (!Shape || !World)
	{
		return true;
	}

	const FTransform ShapeTransform = Shape->GetComponentTransform().GetRelativeTransform(GetComponentTransform()) * FollowerTransform;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerFollowSpotClear), false, Shape->GetOwner());
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByChannel(Overlaps, ShapeTransform.GetLocation(), ShapeTransform.GetRotation(), ObstacleChannel,
		Shape->GetCollisionShape(FollowSettings.Avoidance.Margin), Params);
	return !Overlaps.ContainsByPredicate([this](const FOverlapResult& Overlap)
	{
		return Overlap.bBlockingHit && IsSolidObstacle(Overlap.GetComponent()) &&
			(FollowSettings.Avoidance.bIncludeWorld || Cast<APawn>(Overlap.GetActor()) != nullptr);
	});
}

bool UTerTransformFollowComponent::IsSolidObstacle(const UPrimitiveComponent* Component)
{
	// Triggers and sensors only answer queries; solid things also collide physically.
	return Component && CollisionEnabledHasPhysics(Component->GetCollisionEnabled());
}

FVector UTerTransformFollowComponent::ComputeAvoidancePush(
	const FVector& TargetLocation,
	const float DeltaTime,
	FVector& InOutPullStep,
	bool& bOutStuck)
{
	using namespace TerTransformFollowComponentPrivate;

	bOutStuck = false;
	const UShapeComponent* Shape = AvoidanceShape.Get();
	const UWorld* World = GetWorld();
	if (!Shape || !World)
	{
		SlideSide = 0;
		return FVector::ZeroVector;
	}

	// The test reaches as far as this frame's pull, so a fast pull cannot step through the band in one frame.
	const FTerFollowAvoidanceSettings& Avoidance = FollowSettings.Avoidance;
	const float PullLength = InOutPullStep.Size();
	const float Inflation = 2.0f * Avoidance.Margin + PullLength;
	const FCollisionShape TestShape = Shape->GetCollisionShape(Inflation);
	const FVector ShapeLocation = Shape->GetComponentLocation();
	const FQuat ShapeRotation = Shape->GetComponentQuat();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerFollowAvoidance), false, Shape->GetOwner());
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByChannel(Overlaps, ShapeLocation, ShapeRotation, ObstacleChannel, TestShape, Params);

	const float Band = 2.0f * Avoidance.Margin;
	TArray<TPair<FVector, float>, TInlineAllocator<4>> WorldLimits;
	TArray<const AActor*, TInlineAllocator<4>> CarryingCharacters;
	FVector CharacterPush = FVector::ZeroVector;
	FVector WorldPush = FVector::ZeroVector;
	bool bSliding = false;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Other = Overlap.GetComponent();
		const AActor* OtherActor = Overlap.GetActor();
		if (!Overlap.bBlockingHit || !IsSolidObstacle(Other) || !OtherActor)
		{
			continue;
		}
		const bool bCharacter = Cast<APawn>(OtherActor) != nullptr;
		if (!bCharacter && !Avoidance.bIncludeWorld)
		{
			continue;
		}
		FMTDResult Penetration;
		if (!Other->ComputePenetration(Penetration, TestShape, ShapeLocation, ShapeRotation) || Penetration.Distance <= 0.0f)
		{
			continue;
		}

		// Gap between the real shapes; the pull may close it down to the band and no further.
		const FVector& Outward = Penetration.Direction;
		const float Gap = Inflation - Penetration.Distance;
		const float Allowed = FMath::Max(Gap - Band, 0.0f);
		if (!bCharacter)
		{
			WorldLimits.Emplace(Outward, Allowed);
		}
		else
		{
			const float Blocked = -FVector::DotProduct(InOutPullStep, Outward) - Allowed;
			if (Blocked > 0.0f)
			{
				InOutPullStep += Blocked * Outward;
				// A target on the character's far side is reached by sliding around it instead of waiting at it.
				const FVector Slide = GetSlideAroundDirection(OtherActor->GetActorLocation(), ShapeLocation, TargetLocation);
				InOutPullStep += Slide * Blocked;
				bSliding |= !Slide.IsZero();
			}
			if (!CarryingCharacters.Contains(OtherActor))
			{
				// A character walking into the follower carries it at the band edge (or keeps the gap it had inside the
				// band) instead of running into it first. Its move this frame already happened, so the gap shows it.
				CarryingCharacters.Add(OtherActor);
				const float Approach = FVector::DotProduct(OtherActor->GetVelocity(), Outward) * DeltaTime;
				const float Required = FMath::Min(Band - Gap, Approach);
				const float Missing = Required - FVector::DotProduct(InOutPullStep, Outward);
				if (Required > 0.0f && Missing > 0.0f)
				{
					InOutPullStep += Missing * Outward;
				}
			}
		}
		const float PushDepth = Avoidance.Margin - Gap;
		if (PushDepth > 0.0f)
		{
			(bCharacter ? CharacterPush : WorldPush) += Outward * PushDepth;
		}
	}
	if (!bSliding)
	{
		SlideSide = 0;
	}

	// The world limits the whole step last, so neither a slide nor a carry moves the follower into a wall.
	float PullBlockedByWorld = 0.0f;
	for (const TPair<FVector, float>& Limit : WorldLimits)
	{
		const float Blocked = -FVector::DotProduct(InOutPullStep, Limit.Key) - Limit.Value;
		if (Blocked > 0.0f)
		{
			InOutPullStep += Blocked * Limit.Key;
			PullBlockedByWorld += Blocked;
		}
	}

	// Only a follower kept away from its target is stuck: one that already sits there would jump into the same place.
	const bool bAwayFromTarget =
		FVector::Dist(GetComponentLocation(), TargetLocation) > FollowSettings.AcceptanceRadius + 2.0f * Avoidance.Margin;
	const FVector CharacterDirection = CharacterPush.GetSafeNormal();
	const float OpposingWorld = CharacterDirection.IsZero() ? 0.0f : FVector::DotProduct(WorldPush, CharacterDirection);
	if (OpposingWorld < 0.0f)
	{
		// Squeezed between a character and the world: the character wins, and the follower slides out upward.
		WorldPush -= OpposingWorld * CharacterDirection;
		FVector Escape = FVector::UpVector - FVector::DotProduct(FVector::UpVector, CharacterDirection) * CharacterDirection;
		if (Escape.Normalize())
		{
			WorldPush += Escape * -OpposingWorld;
		}
		bOutStuck = bAwayFromTarget;
	}
	else if (PullLength > UE_KINDA_SMALL_NUMBER && PullBlockedByWorld > BlockedPullFraction * PullLength && bAwayFromTarget)
	{
		// The world holds the follower away from its target, for example from behind a wall.
		bOutStuck = true;
	}
	return CharacterPush + WorldPush;
}

FVector UTerTransformFollowComponent::GetSlideAroundDirection(const FVector& Center, const FVector& From, const FVector& Target)
{
	const FVector FromOffset = (From - Center).GetSafeNormal2D();
	const FVector TargetOffset = (Target - Center).GetSafeNormal2D();
	if (FromOffset.IsZero() || TargetOffset.IsZero())
	{
		return FVector::ZeroVector;
	}

	const float Weight = FMath::Clamp(
		(SlideStartCosine - FVector::DotProduct(FromOffset, TargetOffset)) / (SlideStartCosine - SlideFullCosine), 0.0f, 1.0f);
	if (Weight <= 0.0f)
	{
		return FVector::ZeroVector;
	}
	const float Turn = FVector::CrossProduct(FromOffset, TargetOffset).Z;
	if (SlideSide == 0 || FMath::Abs(Turn) > SlideKeepSideSine)
	{
		SlideSide = Turn >= 0.0f ? 1 : -1;
	}
	return FVector::CrossProduct(FVector::UpVector, FromOffset) * (SlideSide * Weight);
}

void UTerTransformFollowComponent::ApplyAvoidance(
	const FVector& Push,
	const bool bStuck,
	const FTransform& TargetWorldTransform,
	const float DeltaTime)
{
	const FTerFollowAvoidanceSettings& Avoidance = FollowSettings.Avoidance;

	// Deeper overlap means stronger acceleration; the exponential damping keeps any frame rate stable. Once out of the
	// margin the push fades faster, so the follower stops near the margin instead of drifting away.
	AvoidanceVelocity += Push * (Avoidance.Stiffness * DeltaTime);
	const float Damping = Push.IsNearlyZero()
		? Avoidance.Damping * TerTransformFollowComponentPrivate::ReleaseDampingScale
		: Avoidance.Damping;
	AvoidanceVelocity *= FMath::Exp(-Damping * DeltaTime);
	AvoidanceVelocity = AvoidanceVelocity.GetClampedToMaxSize(Avoidance.MaxSpeed);
	if (!AvoidanceVelocity.IsNearlyZero(UE_KINDA_SMALL_NUMBER))
	{
		AddWorldOffset(AvoidanceVelocity * DeltaTime);
	}

	if (!bStuck)
	{
		// Re-arm only after staying free for a while, so a target that keeps getting stuck cannot loop the jump.
		StuckTime = 0.0f;
		FreeTime += DeltaTime;
		if (FreeTime >= Avoidance.StuckTeleportTime)
		{
			bStuckTeleportSpent = false;
		}
		return;
	}
	FreeTime = 0.0f;
	StuckTime += DeltaTime;
	if (Avoidance.StuckTeleportTime > 0.0f && StuckTime >= Avoidance.StuckTeleportTime && !bStuckTeleportSpent)
	{
		bStuckTeleportSpent = true;
		// A jump only helps when the spot is free; a squeezed spot (back to a wall) would squeeze the follower again.
		if (IsSpotClear(TargetWorldTransform))
		{
			TeleportTo(TargetWorldTransform, TEXT("stuck"));
		}
	}
}

void UTerTransformFollowComponent::TeleportTo(const FTransform& TargetWorldTransform, const TCHAR* Reason)
{
	const FTransform FromTransform = GetComponentTransform();
	UE_LOG(LogTer, Log, TEXT("TransformFollowComponent '%s' on '%s' jumped %.0f cm to its target (%s)."), *GetName(),
		*GetNameSafe(GetOwner()), FVector::Dist(FromTransform.GetLocation(), TargetWorldTransform.GetLocation()), Reason);
	SetWorldTransform(TargetWorldTransform);
	AvoidanceVelocity = FVector::ZeroVector;
	StuckTime = 0.0f;
	NotifyTargetReached();
	OnTeleported.Broadcast(FromTransform, GetComponentTransform());
}

void UTerTransformFollowComponent::ResetAvoidanceState()
{
	AvoidanceVelocity = FVector::ZeroVector;
	StuckTime = 0.0f;
	FreeTime = 0.0f;
	bStuckTeleportSpent = false;
	SlideSide = 0;
}
