#pragma once

#include "Boss/Stalker/TerStalkerMachineGunAbility.h"
#include "TerStalkerRetreatFireAbility.generated.h"

// 스토커 후퇴 사격(측면/후방 리포지션, user 2026-11-18). 머신건 몽타주를 그대로 쓰되,
// 몸은 Movement 구간 동안 타겟 반대쪽(월드 방향 고정)으로 곧게 미끄러지고, 그동안 몸 방향은 추적으로 타겟을 향해 돈다.
// 포탑은 처음부터 타겟을 조준해 쏜다. 이동 방향은 Movement 구간이 시작되기 직전 틱의 타겟 위치로 정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerRetreatFireAbility : public UStalkerMachineGunAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// AI 컨트롤러가 패턴 중 매 틱 부른다. 이동이 시작되기 전까지 이동 방향을 타겟 반대쪽으로 갱신한다.
	virtual void UpdateWindupApproach(float DeltaSeconds) override;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	bool bMoving = false;
};
