// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "TerPlayerAbilitySystemComponent.generated.h"

/** Player ability input routing and held-guard restoration. */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerAbilitySystemComponent : public UTerAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UTerPlayerAbilitySystemComponent();
	/** Activates the first spec carrying InputTag, or forwards the press when it is already active. */
	void AbilityInputTagPressed(const FGameplayTag& InputTag);

	/** Forwards the release to the first spec carrying InputTag when it is active. */
	void AbilityInputTagReleased(const FGameplayTag& InputTag);

	/** Rechecks held guard after the current action has finished cleaning up. */
	void RequestActionEvaluation();
	void ResetActionInput();
	/** Actual button press time; automatic held-guard restoration does not update it. */
	double GetLastGuardInputTime() const { return LastGuardInputTime; }
	bool IsGuardInputHeld() const { return bGuardInputHeld; }
	void BeginGuardAttackBlock(float Duration);
	bool IsGuardAttackBlocked() const;

protected:
	virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;

private:
	void HandlePlayerAbilityActivated(UGameplayAbility* Ability);
	void HandlePlayerAbilityEnded(const FAbilityEndedData& Data);
	void EvaluateNextAction();
	FGameplayAbilitySpec* FindAbilitySpecForInputTag(const FGameplayTag& InputTag);
	FPredictionKey GetActivationPredictionKey(const FGameplayAbilitySpec& Spec) const;

	FTimerHandle ActionEvaluationTimer;
	bool bGuardInputHeld = false;
	double LastGuardInputTime = -1.0;
	double GuardAttackBlockedUntil = 0.0;
};
