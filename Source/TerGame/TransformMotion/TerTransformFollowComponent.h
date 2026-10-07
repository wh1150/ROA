// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TerTransformFollowComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTransformFollowTargetReached);

/** Follows a scene-component-local target transform without depending on a particular presentation consumer. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerTransformFollowComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerTransformFollowComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Follow")
	bool ConfigureFollow(USceneComponent* InTargetComponent, FName InTargetSocketName,
		const FTransform& InTargetTransform, const FTerTransformFollowSettings& InSettings);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Follow")
	bool SnapToTarget();

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Follow")
	void SetFollowEnabled(bool bEnabled);

	UPROPERTY(BlueprintAssignable, Category="Ter|Presentation|Follow")
	FTerTransformFollowTargetReached OnTargetReached;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool GetTargetWorldTransform(FTransform& OutTargetTransform) const;
	void NotifyTargetReached();
	bool CanTickFollow() const;

	TWeakObjectPtr<USceneComponent> TargetComponent;
	FName TargetSocketName;
	FTransform TargetTransform;
	FTerTransformFollowSettings FollowSettings;
	bool bFollowEnabled = false;
	bool bHasReachedTarget = false;
};
