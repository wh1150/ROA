// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "TerAbilitySystemComponent.generated.h"

/**
 * Ter-owned Ability System Component.
 *
 * Ter's ability system implementation is intentionally not inherited here.
 * Project-specific ability initialization and set application will be layered
 * on this component as Ter gameplay systems are introduced.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	/** Activates the first spec carrying InputTag, or forwards the press when it is already active. */
	void AbilityInputTagPressed(const FGameplayTag& InputTag);

	/** Forwards the release to the first spec carrying InputTag when it is active. */
	void AbilityInputTagReleased(const FGameplayTag& InputTag);

	/** Rechecks held guard after the current action has finished cleaning up. */
	void RequestActionEvaluation();
	void ResetActionInput();

protected:
	virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;

private:
	void EvaluateNextAction();
	FGameplayAbilitySpec* FindAbilitySpecForInputTag(const FGameplayTag& InputTag);
	FPredictionKey GetActivationPredictionKey(const FGameplayAbilitySpec& Spec) const;

	FTimerHandle ActionEvaluationTimer;
	bool bGuardInputHeld = false;
};
