// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TerTransformFollowComponent.generated.h"

class UShapeComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTransformFollowTargetReached);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTerTransformFollowTeleported, const FTransform& /*FromTransform*/, const FTransform& /*ToTransform*/);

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

	/** Shape tested for avoidance, usually a descendant of this component. Its own collision is never used. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Follow")
	void SetAvoidanceShape(UShapeComponent* InAvoidanceShape);

	/** Lets the consumer pause avoidance, for example while the shape is away from this component. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Follow")
	void SetAvoidanceActive(bool bActive);

	UPROPERTY(BlueprintAssignable, Category="Ter|Presentation|Follow")
	FTerTransformFollowTargetReached OnTargetReached;

	/** Broadcast after the follower jumped straight to its target (too far behind, or stuck). */
	FTerTransformFollowTeleported OnTeleported;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool GetTargetWorldTransform(FTransform& OutTargetTransform) const;
	void NotifyTargetReached();
	bool CanTickFollow() const;
	bool IsAvoidanceRunning() const;
	/** Pulls a target that lies behind world geometry back toward its reference point, like a camera spring arm. */
	FTransform GetReachableTarget(const FTransform& TargetWorldTransform) const;
	/**
	 * Within twice the margin of something solid the pull may not carry the follower further in (InOutPullStep loses its
	 * inward part); within the margin the follower is pushed out. Returns the push depth vector (cm); character pushes
	 * win over opposing world pushes.
	 */
	FVector ComputeAvoidancePush(const FVector& TargetLocation, FVector& InOutPullStep, bool& bOutStuck) const;
	void ApplyAvoidance(const FVector& Push, bool bStuck, const FTransform& TargetWorldTransform, float DeltaTime);
	void TeleportTo(const FTransform& TargetWorldTransform);
	void ResetAvoidanceState();

	TWeakObjectPtr<USceneComponent> TargetComponent;
	FName TargetSocketName;
	FTransform TargetTransform;
	FTerTransformFollowSettings FollowSettings;
	bool bFollowEnabled = false;
	bool bHasReachedTarget = false;

	TWeakObjectPtr<UShapeComponent> AvoidanceShape;
	FVector AvoidanceVelocity = FVector::ZeroVector;
	float StuckTime = 0.0f;
	float FreeTime = 0.0f;
	bool bAvoidanceActive = false;
	/** One stuck teleport until the follower has stayed free for a while, so a target that is itself stuck cannot loop. */
	bool bStuckTeleportSpent = false;
};
