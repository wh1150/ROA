// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystem/TerGameplayAbility.h"

#include "TerGamePhaseAbility.generated.h"

/**
 * Base Gameplay Ability for a globally active Ter game phase.
 *
 * Phase abilities are granted to the GameState ASC by UTerGamePhaseSubsystem,
 * rather than to the ASC of each gameplay actor.
 */
UCLASS(Abstract, HideCategories = Input)
class TERGAME_API UTerGamePhaseAbility : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGamePhaseAbility();

	const FGameplayTag& GetGamePhaseTag() const { return GamePhaseTag; }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/** Tag used by the phase subsystem to apply nested Phase cancellation rules. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ter|Game Phase")
	FGameplayTag GamePhaseTag;
};
