#include "Boss/Stalker/TerStalkerSlamAbility.h"

#include "Combat/TerJustDodgeDetector.h"

void UStalkerSlamAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	HitTargets.Reset();
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

bool UStalkerSlamAbility::ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId)
{
	AActor* Target = Hit.GetActor();
	// 저스트 회피 감지기는 판정 창마다 다시 감지되어야 한다.
	if (Target->IsA<ATerJustDodgeDetector>())
	{
		return true;
	}
	bool bAlreadyHit = false;
	HitTargets.Add(Target, &bAlreadyHit);
	return !bAlreadyHit;
}
