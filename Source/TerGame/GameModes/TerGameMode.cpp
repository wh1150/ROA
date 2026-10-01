// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameMode.h"

#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "AbilitySystem/Phases/TerGamePhaseAbility.h"
#include "AbilitySystem/Phases/TerGamePhaseSubsystem.h"
#include "GameModes/TerGameFlowSubsystem.h"
#include "GameModes/TerGameFlowTags.h"
#include "GameModes/TerGameState.h"
#include "GameModes/TerWorldSettings.h"
#include "System/TerAssetManager.h"
#include "System/TerDeveloperSettings.h"
#include "TerLogChannels.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Engine/World.h"

ATerGameMode::ATerGameMode(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	GameStateClass = ATerGameState::StaticClass();
}

void ATerGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::HandleMatchAssignmentIfNotExpectingOne);
}

void ATerGameMode::InitGameState()
{
	Super::InitGameState();

	ATerGameState* TerGameState = GetGameState<ATerGameState>();
	if (!TerGameState)
	{
		UE_LOG(LogTemp, Error, TEXT("TerGameMode could not resolve ATerGameState."));
		return;
	}

	if (UTerExperienceManagerComponent* ExperienceManager = TerGameState->GetExperienceManagerComponent())
	{
		ExperienceManager->CallOrRegister_OnExperienceLoaded(FOnTerExperienceLoaded::FDelegate::CreateUObject(this, &ThisClass::OnExperienceLoaded));
	}
}

void ATerGameMode::HandleMatchAssignmentIfNotExpectingOne()
{
	FPrimaryAssetId ExperienceId;
	FString ExperienceIdSource;

	if (!ExperienceId.IsValid() && UGameplayStatics::HasOption(OptionsString, TEXT("Experience")))
	{
		const FString ExperienceFromOptions = UGameplayStatics::ParseOption(OptionsString, TEXT("Experience"));
		ExperienceId = FPrimaryAssetId(FPrimaryAssetType(UTerExperienceDefinition::StaticClass()->GetFName()), FName(*ExperienceFromOptions));
		ExperienceIdSource = TEXT("OptionsString");
	}
	
	if (!ExperienceId.IsValid() && GetWorld()->IsPlayInEditor())
	{
		ExperienceId = GetDefault<UTerDeveloperSettings>()->ExperienceOverride;
		ExperienceIdSource = TEXT("DeveloperSettings");
	}

	if (!ExperienceId.IsValid())
	{
		FString ExperienceFromCommandLine;
		if (FParse::Value(FCommandLine::Get(), TEXT("Experience="), ExperienceFromCommandLine))
		{
			ExperienceId = FPrimaryAssetId::ParseTypeAndName(ExperienceFromCommandLine);
			if (!ExperienceId.PrimaryAssetType.IsValid())
			{
				ExperienceId = FPrimaryAssetId(FPrimaryAssetType(UTerExperienceDefinition::StaticClass()->GetFName()), FName(*ExperienceFromCommandLine));
			}
			ExperienceIdSource = TEXT("CommandLine");
		}
	}

	if (!ExperienceId.IsValid())
	{
		ExperienceId = GetExperienceForCurrentWorld();
		ExperienceIdSource = TEXT("WorldSettingsOrDefault");
	}

	if (!IsExperienceRegistered(ExperienceId))
	{
		UE_LOG(LogTerExperience, Error, TEXT("EXPERIENCE: Wanted to use %s (Source: %s) but it is not a registered Experience. Falling back to default."), *ExperienceId.ToString(), *ExperienceIdSource);
		ExperienceId = DefaultExperience;
		ExperienceIdSource = TEXT("Default");
	}

	OnMatchAssignmentGiven(ExperienceId, ExperienceIdSource);
}

bool ATerGameMode::IsExperienceRegistered(const FPrimaryAssetId& ExperienceId) const
{
	if (!ExperienceId.IsValid())
	{
		return false;
	}

	FAssetData AssetData;
	return UTerAssetManager::Get().GetPrimaryAssetData(ExperienceId, AssetData);
}

void ATerGameMode::OnMatchAssignmentGiven(FPrimaryAssetId ExperienceId, const FString& ExperienceIdSource)
{
	if (!IsExperienceRegistered(ExperienceId))
	{
		UE_LOG(LogTerExperience, Error, TEXT("EXPERIENCE: Failed to identify a valid Experience. The loading screen will remain active."));
		return;
	}

	ATerGameState* TerGameState = GetGameState<ATerGameState>();
	UTerExperienceManagerComponent* ExperienceManager = TerGameState ? TerGameState->GetExperienceManagerComponent() : nullptr;
	if (!ExperienceManager)
	{
		UE_LOG(LogTerExperience, Error, TEXT("EXPERIENCE: GameState or ExperienceManager was unavailable while assigning %s."), *ExperienceId.ToString());
		return;
	}

	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Identified %s (Source: %s)"), *ExperienceId.ToString(), *ExperienceIdSource);
	ExperienceManager->SetCurrentExperience(ExperienceId);
}

FPrimaryAssetId ATerGameMode::GetExperienceForCurrentWorld() const
{
	if (const ATerWorldSettings* TerWorldSettings = Cast<ATerWorldSettings>(GetWorldSettings()))
	{
		const FPrimaryAssetId WorldExperienceId = TerWorldSettings->GetDefaultGameplayExperience();
		if (WorldExperienceId.IsValid())
		{
			return WorldExperienceId;
		}
	}

	return DefaultExperience;
}

void ATerGameMode::OnExperienceLoaded(const UTerExperienceDefinition* Experience)
{
	if (!HasAuthority() || !Experience || !GetWorld())
	{
		return;
	}

	if (UTerGamePhaseSubsystem* PhaseSubsystem = GetWorld()->GetSubsystem<UTerGamePhaseSubsystem>())
	{
		PhaseSubsystem->SetExperiencePhaseAbilities(Experience->PhaseAbilities);
		if (Experience->InitialPhaseAbility)
		{
			PhaseSubsystem->StartPhase(Experience->InitialPhaseAbility);
			return;
		}
	}

	// Temporary compatibility path while existing Experiences still use DA_TerPhase_* assets.
	if (UTerGameFlowSubsystem* FlowSubsystem = GetWorld()->GetSubsystem<UTerGameFlowSubsystem>())
	{
		FlowSubsystem->SetExperiencePhaseDefinitions(Experience->PhaseDefinitions);
		FlowSubsystem->TryStartPhase(TerGameTags::GamePhase_Ter_WaitingForPlayers);
	}
}
