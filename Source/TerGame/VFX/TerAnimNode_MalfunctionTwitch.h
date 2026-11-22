#pragma once

#include "Animation/AnimNodeBase.h"
#include "VFX/TerArmorVFXComponent.h"
#include "TerAnimNode_MalfunctionTwitch.generated.h"

/** A bone outside the twitched chain that keeps its pose relative to a bone inside it (e.g. ik_hand_r following hand_r). */
USTRUCT(BlueprintType)
struct TERGAME_API FTerTwitchFollowBone
{
	GENERATED_BODY()

	/** Bone moved by the twitch, such as hand_r. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FName SourceBone;

	/** Bone that follows it. Must not be a descendant of SourceBone, which already follows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FName FollowBone;
};

/** Shakes the bones of damaged parts that the owner's UTerArmorVFXComponent marks as twitching. Passes the pose through otherwise. */
USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerAnimNode_MalfunctionTwitch : public FAnimNode_Base
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Links")
	FPoseLink Source;

	/** Bones that carry the twitch of another bone, for weapons held on IK bones. Evaluated only while a twitch runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings", meta=(PinHiddenByDefault))
	TArray<FTerTwitchFollowBone> FollowBones;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;

private:
	TWeakObjectPtr<const UTerArmorVFXComponent> VFXComponent;
	bool bLookedUpComponent = false;
	/** Written by PreUpdate (game thread), read by Evaluate (worker thread) of the same update. */
	TArray<FTerMalfunctionTwitch> Active;
	double Now = 0.0;
};
