#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerBossRearSweepAbility.generated.h"

// 후방 리포지션 휩쓸기. 타겟이 있는 쪽으로 돌며 휩쓸도록 좌우 Montage를 고른다.
// AttackMontage는 타겟이 왼쪽 뒤일 때(왼쪽으로 회전), RightTargetMontage는 오른쪽 뒤일 때 재생한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossRearSweepAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|RearSweep")
	TObjectPtr<UAnimMontage> RightTargetMontage;

protected:
	virtual UAnimMontage* SelectAttackMontage(float TargetAngle) const override;
};
