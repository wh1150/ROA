#pragma once

#include "CoreMinimal.h"
#include "BoneContainer.h"
#include "BoneIndices.h"
#include "Templates/Function.h"

class UAnimSequenceBase;
class USceneComponent;
class USkeletalMeshComponent;
struct FAnimNotifyEventReference;

enum class ETerBladeSampleResult : uint8
{
	/** Every sample up to the requested time was delivered. */
	Completed,
	/** The callback asked to stop. Delivered samples are already consumed. */
	Stopped,
	/** The animation jumped backwards (loop, section jump, editor scrub). */
	Discontinuous,
	/** The pose or the weapon attachment could not be evaluated. */
	Failed,
};

/**
 * Evaluates a weapon's two blade points directly from a notify's source animation, so callers can sample
 * between rendered frames. Holds no gameplay state; every notify-driven user owns its own instance.
 * The pose ignores AnimBP slot blending, IK and additive layers, like the attack trace always has.
 */
struct TERGAME_API FTerBladePoseSampler
{
	using FOnSample = TFunctionRef<bool(const FVector& Base, const FVector& Tip, float AnimationTime)>;

	/** Builds the bone chain and weapon offsets for this notify instance. Resets on failure. */
	bool Initialize(USkeletalMeshComponent* InAnimationMesh, USceneComponent* WeaponMesh,
		const UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference,
		FName BaseSocket, FName TipSocket, const FVector& BaseOffset = FVector::ZeroVector,
		const FVector& TipOffset = FVector::ZeroVector);
	void Reset();
	bool IsInitialized() const { return bInitialized; }

	/** World positions at AnimationTime, placed with ComponentTransform (defaults to the mesh's current one). */
	bool Evaluate(float AnimationTime, FVector& OutBase, FVector& OutTip,
		const FTransform* ComponentTransform = nullptr) const;

	/** Current time of this notify's source animation (montage positions converted to the segment's asset). */
	bool GetAnimationTime(const FAnimNotifyEventReference& EventReference, float& OutAnimationTime) const;

	/**
	 * Delivers fixed-interval samples after the last delivered one, up to AnimationTime (clamped to the notify).
	 * bIncludeEnd also delivers AnimationTime itself. With PreviousComponentTransform, each sample's mesh transform
	 * is blended from it to the current one by the sample's position in this call's time range, so samples follow
	 * character movement within the frame. State advances before each callback, so the callback may Reset().
	 */
	ETerBladeSampleResult SampleUntil(float AnimationTime, bool bIncludeEnd, float Interval, FOnSample OnSample,
		const FTransform* PreviousComponentTransform = nullptr);

	float GetStartTime() const { return StartTime; }
	float GetEndTime() const { return EndTime; }
	float GetLastSampleTime() const { return LastSampleTime; }
	USkeletalMeshComponent* GetAnimationMesh() const { return AnimationMesh.Get(); }

private:
	TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
	TWeakObjectPtr<const UAnimSequenceBase> SourceAnimation;
	FBoneContainer PoseBones;
	FCompactPoseBoneIndex AttachBoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
	FTransform AttachSocketTransform = FTransform::Identity;
	FTransform WeaponRelativeTransform = FTransform::Identity;
	FVector LocalBase = FVector::ZeroVector;
	FVector LocalTip = FVector::ZeroVector;
	float StartTime = 0.0f;
	float EndTime = 0.0f;
	float LastSampleTime = 0.0f;
	int32 NextSampleIndex = 1;
	int32 MontageInstanceId = INDEX_NONE;
	bool bLastSampleWasEnd = false;
	bool bInitialized = false;
};
