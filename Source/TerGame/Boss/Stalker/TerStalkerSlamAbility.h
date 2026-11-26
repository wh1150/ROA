#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerSlamAbility.generated.h"

// 스토커 내려찍기. 앞발/몸통 판정과 착지 충격파 판정이 따로 열리지만, 한 번의 슬램에서 같은 대상은 한 번만 맞는다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerSlamAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual bool ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId) override;

private:
	// 이번 슬램에서 이미 맞은 대상.
	TSet<TWeakObjectPtr<AActor>> HitTargets;
};
