#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_EnemyAttack.generated.h"

class ATeMeleerWalkerCharacter;

UCLASS()
class TERENEMY_API UTerGA_EnemyAttack : public UTerGameplayAbility {
	GENERATED_BODY()
	
public:
	UTerGA_EnemyAttack();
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

	TWeakObjectPtr<ATeMeleerWalkerCharacter> ActiveEnemy;
	
	float WeakDamage = 0.f;
	float WeakPoiseDamage = 0.f;
	float StrongDamage = 0.f;
	float StrongPoiseDamage = 0.f;
};
