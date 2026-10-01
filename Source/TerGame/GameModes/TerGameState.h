// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "ModularGameState.h"
#include "TerGameState.generated.h"

class UAbilitySystemComponent;
class UTerExperienceManagerComponent;
class UTerAbilitySystemComponent;
class UTerGameFlowSubsystem;

/**
 * Ter GameState owning the project GAS component, experience loading component,
 * and the replicated global phase state.
 */
UCLASS()
class TERGAME_API ATerGameState : public AModularGameStateBase, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATerGameState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerAbilitySystemComponent* GetTerAbilitySystemComponent() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Experience")
	UTerExperienceManagerComponent* GetExperienceManagerComponent() const { return ExperienceManagerComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|GameFlow")
	const FGameplayTag& GetCurrentPhaseTag() const { return CurrentPhaseTag; }

	void SetCurrentPhaseTag(const FGameplayTag& NewPhaseTag);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_CurrentPhaseTag(FGameplayTag OldPhaseTag);

	friend class UTerGameFlowSubsystem;

	UPROPERTY(VisibleAnywhere, Category="Ter|AbilitySystem")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Experience")
	TObjectPtr<UTerExperienceManagerComponent> ExperienceManagerComponent;

	UPROPERTY(ReplicatedUsing=OnRep_CurrentPhaseTag)
	FGameplayTag CurrentPhaseTag;
};
