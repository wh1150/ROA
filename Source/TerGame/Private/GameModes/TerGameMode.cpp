// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameMode.h"

#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameState.h"
#include "Engine/World.h"

ATerGameMode::ATerGameMode(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	GameStateClass = ATerGameState::StaticClass();
}

void ATerGameMode::InitGameState()
{
	Super::InitGameState();

	if (!DefaultExperience.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("TerGameMode has no DefaultExperience configured."));
		return;
	}

	ATerGameState* TerGameState = GetGameState<ATerGameState>();
	if (!TerGameState)
	{
		UE_LOG(LogTemp, Error, TEXT("TerGameMode could not resolve ATerGameState."));
		return;
	}

	if (UTerExperienceManagerComponent* ExperienceManager = TerGameState->GetExperienceManagerComponent())
	{
		ExperienceManager->SetCurrentExperience(DefaultExperience);
	}
}
