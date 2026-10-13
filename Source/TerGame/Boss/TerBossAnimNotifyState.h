#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "TerBossAnimNotifyState.generated.h"

// 타격/가드 가능 구간의 시작과 끝을 이벤트로 전달한다. 실제 규칙은 공격 Ability가 처리한다.
UCLASS(meta=(DisplayName="Boss Gameplay Window"))
class TERGAME_API UBossAnimNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
	FGameplayTag BeginEventTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
	FGameplayTag EndEventTag;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
