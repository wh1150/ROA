// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameState.h"

#include "AbilitySystem/Phases/TerGamePhaseSubsystem.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameFlowSubsystem.h"
#include "GameplayEffectTypes.h"
#include "Net/UnrealNetwork.h"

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

void ATerGameState::SetCurrentPhaseTag(const FGameplayTag& NewPhaseTag)
{
	if (HasAuthority())
	{
		CurrentPhaseTag = NewPhaseTag;
	}
}

void ATerGameState::OnRep_CurrentPhaseTag(FGameplayTag OldPhaseTag)
{
	if (UWorld* World = GetWorld())
	{
		if (UTerGamePhaseSubsystem* PhaseSubsystem = World->GetSubsystem<UTerGamePhaseSubsystem>())
		{
			PhaseSubsystem->NotifyReplicatedPhaseChanged(OldPhaseTag, CurrentPhaseTag);
		}

		if (UTerGameFlowSubsystem* FlowSubsystem = World->GetSubsystem<UTerGameFlowSubsystem>())
		{
			FlowSubsystem->NotifyReplicatedPhaseChanged(OldPhaseTag, CurrentPhaseTag);
		}
	}
}

void ATerGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, CurrentPhaseTag);
}
