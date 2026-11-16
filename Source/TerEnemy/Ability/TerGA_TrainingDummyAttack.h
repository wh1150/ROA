#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_TrainingDummyAttack.generated.h"

class ATerTrainingDummyCharacter;

/** Plays the dummy's requested training montage and dispatches its trace hits through the normal combat path. */
UCLASS()
class TERENEMY_API UTerGA_TrainingDummyAttack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGA_TrainingDummyAttack();
	void AbortTrainingAttack();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride);

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	TWeakObjectPtr<ATerTrainingDummyCharacter> ActiveDummy;
};
