#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerBossAnchorNotifyState.generated.h"

// 집게나 다리가 땅/대상에 박혀 있는 구간. 이 구간 동안 보스에 Boss.State.Anchored를 붙여
// 공격 중 이동(추격·회전)을 멈춘다. 땅에 박지 않는 공격에는 깔지 않는다.
UCLASS(meta=(DisplayName="Boss Anchored"))
class TERGAME_API UBossAnchorNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("Anchored"); }
};
