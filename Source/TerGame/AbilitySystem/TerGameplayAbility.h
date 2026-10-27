// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TerGameplayAbility.generated.h"

/**
 * Ter-owned base Gameplay Ability.
 *
 * Gameplay Effects remain native UGameplayEffect classes or Blueprint
 * subclasses; this class only defines the Ter ability policy surface.
 */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility();
	virtual bool CommitAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) override;

	/** Called by the player ASC's actual activation/end notifications, including Blueprint abilities. */
	void NotifyPlayerAbilityActivated(UAbilitySystemComponent* AbilitySystem);
	void NotifyPlayerAbilityEnded(UAbilitySystemComponent* AbilitySystem, bool bWasCancelled);

private:
	void SendPlayerAbilityEvent(UAbilitySystemComponent* AbilitySystem, FGameplayTag EventTag, float Magnitude = 0.0f) const;
	bool bPlayerCommitEventSent = false;
	uint32 PlayerActivationSerial = 0;
};
