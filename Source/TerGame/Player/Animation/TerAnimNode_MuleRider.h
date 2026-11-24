#pragma once

#include "Animation/AnimNodeBase.h"
#include "TerAnimNode_MuleRider.generated.h"

/** Mounted performance only. The support contacts follow the carrier; mass above them lags behind it. */
USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerAnimNode_MuleRider : public FAnimNode_Base
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Links") FPoseLink Source;
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* Instance) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
private:
	friend class FTerMuleRiderInertiaTest;
	struct FSpring
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		void Step(const FVector& Target, double Frequency, double Damping, double Dt, double Limit);
	};
	void Advance(const FTransform& Frame, float Dt);
	void ResetMotion();
	// Fixed UEFN topology; indices and parent indices are cached when the anim graph caches its bones.
	TArray<FCompactPoseBoneIndex> Bones;
	TArray<FCompactPoseBoneIndex> Parents;
	FTransform FrameWorld;
	FTransform LastFrame;
	FVector LastVelocity = FVector::ZeroVector;
	FSpring Pelvis, Chest, Head, Displacement;
	float DeltaSeconds = 0;
	float MountedTime = 0;
	bool bMounted = false;
	bool bHasFrame = false;
};
