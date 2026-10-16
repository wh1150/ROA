// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerTransformFollowComponent.h"

#include "Components/ShapeComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformFollowComponent)

namespace TerTransformFollowComponentPrivate
{
	// "Solid" means solid to a walking character: things that block the Pawn channel. Triggers and sensors only overlap.
	constexpr ECollisionChannel ObstacleChannel = ECC_Pawn;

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
		TeleportTo(TargetWorldTransform);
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
	const FVector Push = bAvoiding ? ComputeAvoidancePush(TargetLocation, PullStep, bStuck) : FVector::ZeroVector;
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
	// A sweep that already starts inside something cannot tell where free space is; the push handles that case.
	if (!World->SweepSingleByChannel(Hit, ShapeStart.GetLocation(), ShapeEnd.GetLocation(), ShapeEnd.GetRotation(),
		ObstacleChannel, Shape->GetCollisionShape(FollowSettings.Avoidance.Margin), Params) ||
		!Hit.bBlockingHit || Hit.bStartPenetrating)
	{
		return TargetWorldTransform;
	}

	FTransform Reachable = TargetWorldTransform;
	Reachable.SetLocation(FMath::Lerp(StartTransform.GetLocation(), TargetWorldTransform.GetLocation(), Hit.Time));
	return Reachable;
}

FVector UTerTransformFollowComponent::ComputeAvoidancePush(
	const FVector& TargetLocation,
	FVector& InOutPullStep,
	bool& bOutStuck) const
{
	using namespace TerTransformFollowComponentPrivate;

	bOutStuck = false;
	const UShapeComponent* Shape = AvoidanceShape.Get();
	const UWorld* World = GetWorld();
	if (!Shape || !World)
	{
		return FVector::ZeroVector;
	}

	const FTerFollowAvoidanceSettings& Avoidance = FollowSettings.Avoidance;
	const FCollisionShape TestShape = Shape->GetCollisionShape(2.0f * Avoidance.Margin);
	const FVector ShapeLocation = Shape->GetComponentLocation();
	const FQuat ShapeRotation = Shape->GetComponentQuat();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerFollowAvoidance), false, Shape->GetOwner());
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByChannel(Overlaps, ShapeLocation, ShapeRotation, ObstacleChannel, TestShape, Params);

	const float PullLength = InOutPullStep.Size();
	float PullBlockedByWorld = 0.0f;
	FVector CharacterPush = FVector::ZeroVector;
	FVector WorldPush = FVector::ZeroVector;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Other = Overlap.GetComponent();
		if (!Overlap.bBlockingHit || !Other)
		{
			continue;
		}
		const bool bCharacter = Cast<APawn>(Overlap.GetActor()) != nullptr;
		if (!bCharacter && !Avoidance.bIncludeWorld)
		{
			continue;
		}
		FMTDResult Penetration;
		if (!Other->ComputePenetration(Penetration, TestShape, ShapeLocation, ShapeRotation) || Penetration.Distance <= 0.0f)
		{
			continue;
		}

		const float Inward = FVector::DotProduct(InOutPullStep, Penetration.Direction);
		if (Inward < 0.0f)
		{
			InOutPullStep -= Inward * Penetration.Direction;
			PullBlockedByWorld += bCharacter ? 0.0f : -Inward;
		}
		const float PushDepth = Penetration.Distance - Avoidance.Margin;
		if (PushDepth > 0.0f)
		{
			(bCharacter ? CharacterPush : WorldPush) += Penetration.Direction * PushDepth;
		}
	}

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
		bOutStuck = true;
	}
	else if (PullLength > UE_KINDA_SMALL_NUMBER && PullBlockedByWorld > BlockedPullFraction * PullLength &&
		FVector::Dist(GetComponentLocation(), TargetLocation) > FollowSettings.AcceptanceRadius + 2.0f * Avoidance.Margin)
	{
		// The world holds the follower away from its target, for example from behind a wall.
		bOutStuck = true;
	}
	return CharacterPush + WorldPush;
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
		TeleportTo(TargetWorldTransform);
	}
}

void UTerTransformFollowComponent::TeleportTo(const FTransform& TargetWorldTransform)
{
	const FTransform FromTransform = GetComponentTransform();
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
}
