// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerFloatingMotionComponent.h"

#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerFloatingMotionComponent)

UTerFloatingMotionComponent::UTerFloatingMotionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetComponentTickEnabled(false);
}

void UTerFloatingMotionComponent::ConfigureFloatingMotion(const FTerFloatingMotionSettings& InSettings)
{
	FloatingMotionSettings = InSettings;
	BaseRelativeTransform = GetRelativeTransform();
	ElapsedTime = 0.0f;
}

void UTerFloatingMotionComponent::SetFloatingMotionEnabled(const bool bEnabled)
{
	bFloatingMotionEnabled = bEnabled && GetAttachParent();
	if (!bFloatingMotionEnabled)
	{
		SetRelativeTransform(BaseRelativeTransform);
	}
	SetComponentTickEnabled(CanTickFloatingMotion());
}

void UTerFloatingMotionComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	USceneComponent* ParentComponent = GetAttachParent();
	if (!bFloatingMotionEnabled || !ParentComponent)
	{
		SetComponentTickEnabled(false);
		return;
	}

	ElapsedTime += DeltaTime;
	// WeaponPresentation supplies the Character Mesh-based Follow component as this parent.
	// Keep that delayed position and immediate rotation intact, then apply only the world-Z float offset.
	FTransform WorldTransform = BaseRelativeTransform * ParentComponent->GetComponentTransform();
	WorldTransform.AddToTranslation(FVector::UpVector * FloatingMotionSettings.Amplitude *
		FMath::Sin(ElapsedTime * UE_TWO_PI * FloatingMotionSettings.FrequencyHz +
			FMath::DegreesToRadians(FloatingMotionSettings.PhaseOffsetDegrees)));
	SetWorldTransform(WorldTransform);
}

bool UTerFloatingMotionComponent::CanTickFloatingMotion() const
{
	const UWorld* World = GetWorld();
	return bFloatingMotionEnabled && GetAttachParent() && (!World || World->GetNetMode() != NM_DedicatedServer);
}
