// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystemInterface.h"
#include "ModularGameState.h"
#include "TerGameState.generated.h"

class UAbilitySystemComponent;
class UTerExperienceManagerComponent;
class UTerAbilitySystemComponent;

/**
 * Ter GameState owning the project GAS component and Ter-derived experience
 * loading component.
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

private:
	UPROPERTY(VisibleAnywhere, Category="Ter|AbilitySystem")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Experience")
	TObjectPtr<UTerExperienceManagerComponent> ExperienceManagerComponent;
};
