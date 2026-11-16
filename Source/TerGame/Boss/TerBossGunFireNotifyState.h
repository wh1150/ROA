#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Boss/TerBossGunComponent.h"
#include "TerBossGunFireNotifyState.generated.h"

// 구간 동안 보스의 UBossGunComponent가 사격한다. 어느 패턴 몽타주에든 깔 수 있다(GA 수정 불필요).
// 몽타주가 끊기면 NotifyEnd로 멈춘다.
UCLASS(meta=(DisplayName="Boss Gun Fire"))
class TERGAME_API UBossGunFireNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
	FBossGunFireSettings Settings;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};

// 구간 동안 총이 과열된다: 총구 연기, 약점(포탑) 피해 배율. 몽타주가 끊기면 NotifyEnd로 풀린다.
UCLASS(meta=(DisplayName="Boss Gun Overheat"))
class TERGAME_API UBossGunOverheatNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
