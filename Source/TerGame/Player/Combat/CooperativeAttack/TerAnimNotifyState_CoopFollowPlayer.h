#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_CoopFollowPlayer.generated.h"

/** 협공 공격 몽타주 구간 동안 공격 기준점이 플레이어를 따라가게 합니다. 구간이 끝나면 그 자리에 고정됩니다. */
UCLASS(meta=(DisplayName="Ter Coop Follow Player"))
class TERGAME_API UTerAnimNotifyState_CoopFollowPlayer : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	/** 켜면 구간 동안 플레이어 위치를 따라갑니다. 구간이 시작된 순간의 플레이어와의 거리를 유지합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Follow Player")
	bool bFollowLocation = true;

	/** 켜면 플레이어가 보는 방향도 따라 돕니다. 끄면 구간 시작 순간의 방향을 유지합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Follow Player")
	bool bFollowRotation = false;

	/** 따라가는 속도입니다. 0이면 바로 붙어서 따라가고, 값이 클수록 빠르게, 작을수록 느긋하게 따라갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Follow Player", meta=(ClampMin="0.0"))
	float FollowSpeed = 0.0f;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
