// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerTransformFollowComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformFollowComponent)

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

	SetWorldTransform(TargetWorldTransform);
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

	SetWorldRotation(TargetWorldTransform.GetRotation());
	SetWorldScale3D(TargetWorldTransform.GetScale3D());
	const FVector CurrentLocation = GetComponentLocation();
	const FVector TargetLocation = TargetWorldTransform.GetLocation();
	if (FVector::DistSquared(CurrentLocation, TargetLocation) <= FMath::Square(FollowSettings.AcceptanceRadius))
	{
		NotifyTargetReached();
		return;
	}
	bHasReachedTarget = false;

	SetWorldLocation(FMath::VInterpTo(CurrentLocation, TargetLocation, DeltaTime, FollowSettings.InterpolationSpeed));
	if (FVector::DistSquared(GetComponentLocation(), TargetLocation) <= FMath::Square(FollowSettings.AcceptanceRadius))
	{
		NotifyTargetReached();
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
