#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_MeleeWalkerAttack.generated.h"

class ATerMeleeWalkerCharacter;

UCLASS()
class TERENEMY_API UTerGA_MeleeWalkerAttack : public UTerGameplayAbility {
	GENERATED_BODY()
	
public:
	UTerGA_MeleeWalkerAttack();
	bool EndComboAttack();
	void SetAttackDamage(float InWeakDamage, float InWeakPoiseDamage, float InStrongDamage, float InStrongPoiseDamage);
	void AbortAttackGA();
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	
private:
	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride);
	
	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	void FinishAttack(bool bWasCancelled);

	TWeakObjectPtr<ATerMeleeWalkerCharacter> ActiveEnemy;
	
	bool bContinuingCombo = false;
	bool bAnimStarted = false;
	float WeakDamage = 0.f;
	float WeakPoiseDamage = 0.f;
	float StrongDamage = 0.f;
	float StrongPoiseDamage = 0.f;
};
