#pragma once

#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "TerAnimNode_FootLock.generated.h"

USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerFootLockLeg
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference ThighBone;

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference CalfBone;

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference FootBone;

	// 0.5 이상이면 이 다리가 디딘 구간이다. 걸음 애니메이션에 굽는다.
	UPROPERTY(EditAnywhere, Category="Leg")
	FName LockCurveName;
};

// 디딘 다리를 월드에 고정하고, 들어 올리면 애니메이션의 착지 위치로 서서히 되돌린다.
// 다족 보스가 걸으면서 몸을 돌려도 디딘 발이 미끄러지지 않고, 다음 걸음이 돈 방향으로 내디뎌진다.
USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerAnimNode_FootLock : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Settings")
	TArray<FTerFootLockLeg> Legs;

	// 다리를 든 뒤 고정 위치에서 애니메이션 위치로 돌아가는 시간.
	UPROPERTY(EditAnywhere, Category="Settings", meta=(ClampMin="0", Units="s"))
	float ReleaseBlendTime = 0.25f;

	// 고정 위치가 애니메이션 위치에서 이만큼(메시 공간 cm) 벗어나면 디딘 중이라도 놓는다.
	UPROPERTY(EditAnywhere, Category="Settings", meta=(ClampMin="0"))
	float MaxLockDistance = 250.0f;

	// 한 프레임에 컴포넌트가 이만큼(cm) 넘게 움직이면 순간이동으로 보고 고정을 모두 푼다.
	UPROPERTY(EditAnywhere, Category="Settings", meta=(ClampMin="0"))
	float TeleportDistance = 500.0f;

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;

protected:
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

private:
	struct FLegState
	{
		FTransform LockedWorld;
		FVector ReleaseOffset = FVector::ZeroVector;
		FQuat ReleaseRotation = FQuat::Identity;
		float ReleaseAlpha = 1.0f;
		bool bLocked = false;
	};

	TArray<FLegState> States;
	FVector LastComponentLocation = FVector::ZeroVector;
	float DeltaTime = 0.0f;
	bool bHasLastComponentLocation = false;
};
