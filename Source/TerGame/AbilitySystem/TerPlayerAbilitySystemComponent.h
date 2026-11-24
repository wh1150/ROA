// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "TerPlayerAbilitySystemComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FTerPlayerInputTagPressed, FGameplayTag);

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

	/** Rechecks buffered dash attack and held guard after action cleanup. */
	void RequestActionEvaluation();
	void ResetActionInput();
	/** Fresh action button presses, available to a grab QTE while normal abilities are blocked. */
	FTerPlayerInputTagPressed OnInputTagPressed;
	/** Actual button press time; automatic held-guard restoration does not update it. */
	double GetLastGuardInputTime() const { return LastGuardInputTime; }
	bool IsGuardInputHeld() const { return bGuardInputHeld; }
	uint32 GetGuardInputSerial() const { return GuardInputSerial; }
	void BeginGuardAttackBlock(float Duration);
	bool IsGuardAttackBlocked() const;

protected:
	virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;

private:
	bool TryRideFromPerfectGuard();
	void HandlePlayerAbilityActivated(UGameplayAbility* Ability);
	void HandlePlayerAbilityEnded(const FAbilityEndedData& Data);
	void EvaluateNextAction();
	FGameplayAbilitySpec* FindAbilitySpecForInputTag(const FGameplayTag& InputTag);
	FPredictionKey GetActivationPredictionKey(const FGameplayAbilitySpec& Spec) const;

	FTimerHandle ActionEvaluationTimer;
	FGameplayAbilitySpecHandle PendingDashAttack;
	bool bGuardInputHeld = false;
	uint32 GuardInputSerial = 0;
	double LastGuardInputTime = -1.0;
	double GuardAttackBlockedUntil = 0.0;
};
