// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TerTransformFollowComponent.generated.h"

class UPrimitiveComponent;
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
	/** True when nothing solid lies within the margin of the avoidance shape placed at FollowerTransform. */
	bool IsSpotClear(const FTransform& FollowerTransform) const;
	/** Only shapes that also collide physically are in the way; query-only triggers and sensors are not. */
	static bool IsSolidObstacle(const UPrimitiveComponent* Component);
	/**
	 * The pull may not carry the follower within twice the margin of something solid (InOutPullStep loses that inward
	 * part); within the margin the follower is pushed out. Around characters the lost pull slides the follower toward a
	 * target on their far side, and a character walking into the follower carries it along. Returns the push depth
	 * vector (cm); character pushes win over opposing world pushes.
	 */
	FVector ComputeAvoidancePush(const FVector& TargetLocation, float DeltaTime, FVector& InOutPullStep, bool& bOutStuck);
	/**
	 * Horizontal direction around a character's vertical axis (Center) toward a Target on its far side, scaled 0..1 by
	 * how far around the character the target lies. Zero when the target is on the follower's side. Updates SlideSide.
	 */
	FVector GetSlideAroundDirection(const FVector& Center, const FVector& From, const FVector& Target);
	void ApplyAvoidance(const FVector& Push, bool bStuck, const FTransform& TargetWorldTransform, float DeltaTime);
	/** Reason goes to the log, so unexpected jumps (and the effects they replay) can be traced. */
	void TeleportTo(const FTransform& TargetWorldTransform, const TCHAR* Reason);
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
	/** Way around a character (1 counter-clockwise seen from above, -1 clockwise, 0 not sliding), kept while the target is straight behind it. */
	int8 SlideSide = 0;

	/** Sliding around a character starts when the target lies this far around it (cosine of 40 degrees)... */
	static constexpr float SlideStartCosine = 0.766f;
	/** ...and takes the whole blocked pull from 90 degrees on. */
	static constexpr float SlideFullCosine = 0.0f;
	/** Closer than this (sine of 15 degrees) to straight behind, the follower keeps the way it already took. */
	static constexpr float SlideKeepSideSine = 0.259f;
	/** Triggers and sensors the reachable-target sweep may look past before giving up. */
	static constexpr int32 MaxSensorsSkipped = 4;
};
