#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerSlamAbility.generated.h"

// 스토커 내려찍기. 앞발/몸통 판정과 착지 충격파 판정이 따로 열리지만, 한 번의 슬램에서 같은 대상은 한 번만 맞는다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerSlamAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	// 공격 중 이동(UStalkerAttackAbility)을 쓰지 않는다. 범위가 넓은 내려찍기라 따라갈 필요가 없다(user 2026-11-26).
	// 시트의 WindupApproachEveryWindow(선딜 접근을 구간마다 다시 열기)는 그대로 쓴다.
	virtual bool AllowsAttackMove() const override { return false; }
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual bool ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId) override;

private:
	// 이번 슬램에서 이미 맞은 대상.
	TSet<TWeakObjectPtr<AActor>> HitTargets;
};
