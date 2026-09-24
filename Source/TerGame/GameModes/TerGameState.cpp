// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameState.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameplayEffectTypes.h"

ATerGameState::ATerGameState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	ExperienceManagerComponent = CreateDefaultSubobject<UTerExperienceManagerComponent>(TEXT("ExperienceManagerComponent"));
}

UAbilitySystemComponent* ATerGameState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}
