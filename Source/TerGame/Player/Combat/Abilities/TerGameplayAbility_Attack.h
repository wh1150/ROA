#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Engine/HitResult.h"
#include "Engine/TimerHandle.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerGameplayAbility_Attack.generated.h"

class UTerComboComponent;
class UTerAttackTraceComponent;

/** Ground-only combo attacks. */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility_Attack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Attack();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Attack")
	ETerAttackInput AttackInput = ETerAttackInput::Weak;

private:
	void ResolveArmorDamage(const FGameplayTag& AttackTag);

	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& HitResult);

	void OnTransitionReady();
	void OnCanMove();
	void CheckMontageEnd();

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	TWeakObjectPtr<UTerComboComponent> ActiveCombo;
	TWeakObjectPtr<UTerAttackTraceComponent> ActiveTrace;
	FTimerHandle MontageEndTimer;
	ETerEquipmentSlot ActiveEquipmentSlot = ETerEquipmentSlot::None;
	FGameplayTag ActiveAttackTag;
	float ActiveDamageMultiplier = 0.0f;
	float ActivePoiseDamage = 0.0f;
	int32 ActiveWeakArmorDamage = 0;
	int32 ActiveStrongArmorDamage = 0;
	int32 ActiveSpecialArmorDamage = 0;
};
