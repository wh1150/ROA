#pragma once

#include "CoreMinimal.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerBossInchPunchAbility.generated.h"

class UNiagaraSystem;

// 짧은 펀치 후 Montage의 Explosion 이벤트에서 손끝 범위 피해를 한 번 발생시킨다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossInchPunchAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion")
	FName ExplosionSocket = TEXT("Muzzle_01");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion", meta=(ClampMin="1", Units="cm"))
	float ExplosionRadius = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion", meta=(ClampMin="0"))
	float ExplosionDamage = 70.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion", meta=(ClampMin="0"))
	float ExplosionPoiseDamage = 300.0f;

	/** Explosion reaction stage, independent of the melee pattern default. Unspecified = Light. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ExplosionReactionStage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion")
	bool bExplosionCanBeGuarded = true;

	// Attack identity of the explosion hit (e.g. Ter.Attack.Crunch.InchPunch).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion", meta=(Categories="Ter.Attack"))
	FGameplayTag ExplosionAttackTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion")
	TObjectPtr<UNiagaraSystem> ExplosionEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Explosion", meta=(ClampMin="0.01"))
	float ExplosionEffectScale = 3.0f;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	bool bExploded = false;
};
