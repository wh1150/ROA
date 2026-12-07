// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameMode.h"
#include "LoadingScreenManager.h"

#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "AbilitySystem/Phases/TerGamePhaseAbility.h"
#include "AbilitySystem/Phases/TerGamePhaseSubsystem.h"
#include "GameModes/TerGameFlowSubsystem.h"
#include "GameModes/TerGameFlowTags.h"
#include "GameModes/TerGameState.h"
#include "GameModes/TerWorldSettings.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveTags.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Progress/TerGlobalWorldProgressSubsystem.h"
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
	if (const UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>())
	{
		bIsTitleWorld = Progress->GetCurrentMapPackage() == TEXT("/Game/Ter/Map/L_MainMenu");
		if (bIsTitleWorld)
		{
			if (UGameInstance* GameInstance = GetGameInstance())
			{
				GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>()->EndGameplaySession();
			}
		}
	}

	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::HandleMatchAssignmentIfNotExpectingOne);
}

void ATerGameMode::InitGameState()
{
	Super::InitGameState();
	UGameInstance* GameInstance = GetGameInstance();
	if (!GetWorld() || !GetWorld()->IsGameWorld() || !GameInstance)
	{
		return;
	}
	if (ULoadingScreenManager* Loading = GameInstance->GetSubsystem<ULoadingScreenManager>())
	{
		LoadingVisibilityHandle = Loading->OnLoadingScreenVisibilityChangedDelegate().AddUObject(this, &ThisClass::HandleLoadingScreenVisibilityChanged);
	}
	if (UTerSaveGameSubsystem* Save = GameInstance->GetSubsystem<UTerSaveGameSubsystem>())
	{
		Save->OnPendingLoadFailed.AddUniqueDynamic(this, &ThisClass::HandlePendingLoadFailed);
		LoadStartedHandle = Save->OnRuntimeLoadStarted.AddUObject(this, &ThisClass::HandleRuntimeLoadStarted);
		SectionsAppliedHandle = Save->OnSaveSectionsApplied.AddUObject(this, &ThisClass::HandleSaveSectionsApplied);
		Save->CanStartRuntimeLoad.BindUObject(this, &ThisClass::CanStartPlayerLoad);
		PlayerLoadListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerSaveOperationCompletedMessage>(
			TerSaveTags::Message_LoadCompleted, this, &ThisClass::HandlePlayerLoadCompleted);
	}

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

void ATerGameMode::HandlePendingLoadFailed(const FString& SlotName)
{
	if (bIsTitleWorld || !HasAuthority() || GetNetMode() == NM_Client
		|| bPendingLoadFailureTravelRequested || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}

	bPendingLoadFailureTravelRequested = true;
	bSaveRuntimeFailureLatched = true;
	UE_LOG(LogTer, Warning, TEXT("Queued save '%s' failed; returning to the title without saving."), *SlotName);
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::ReturnToTitleAfterStartupFailure);
}

void ATerGameMode::ReturnToTitleAfterStartupFailure()
{
	if (!HasAuthority() || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	// PreLoadMap resets the old loading failure and keeps travel covered until the title is ready.
	UGameplayStatics::OpenLevelBySoftObjectPtr(this,
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Ter/Map/M1_OldCity/L_M1_OldCity_P.L_M1_OldCity_P"))));
}

void ATerGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	RegisterSaveSectionBundle(NewPlayer ? NewPlayer->GetPlayerState<ATerPlayerState>() : nullptr);
	TryStartGameplayRuntime();
}

bool ATerGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// Only the preparation pass may create a pawn before the Experience is ready.
	return (bPreparingInitialPlayers || IsExperienceLoaded()) && Super::PlayerCanRestart_Implementation(Player);
}

bool ATerGameMode::IsExperienceLoaded() const
{
	const ATerGameState* TerGameState = GetGameState<ATerGameState>();
	const UTerExperienceManagerComponent* ExperienceManager = TerGameState ? TerGameState->GetExperienceManagerComponent() : nullptr;
	return ExperienceManager && ExperienceManager->IsExperienceLoaded();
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
		if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>()) Loading->SetLoadingFailure(TEXT("No valid gameplay Experience was configured for this map."));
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
	LoadedExperience = Experience;
	if (ATerGameState* TerGameState = GetGameState<ATerGameState>())
	{
		for (APlayerState* PlayerState : TerGameState->PlayerArray)
		{
			RegisterSaveSectionBundle(Cast<ATerPlayerState>(PlayerState));
		}
	}
	TryStartGameplayRuntime();
}

void ATerGameMode::HandleSaveSectionBundleReady(ATerPlayerState* PlayerState)
{
	(void)PlayerState;
	TryStartGameplayRuntime();
}

void ATerGameMode::RegisterSaveSectionBundle(ATerPlayerState* PlayerState)
{
	if (!PlayerState)
	{
		return;
	}

	PlayerState->OnSaveSectionBundleReady.RemoveAll(this);
	PlayerState->OnSaveSectionBundleReady.AddUObject(this, &ThisClass::HandleSaveSectionBundleReady);
	RegisterRespawnInput(PlayerState);
}

void ATerGameMode::TryStartGameplayRuntime()
{
	if (bGameplayRuntimeStarted || bSaveRuntimeFailureLatched || !HasAuthority() || !LoadedExperience || !GetWorld() || !bInitialWorldPrepared || !IsExperienceLoaded())
	{
		return;
	}

	if (bInLevelNewGameRequested && !bInitialPlacementSucceeded)
	{
		return;
	}

	const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
	if (Loading && Loading->GetLoadingScreenDisplayStatus()) return;
	UTerWorldProgressSubsystem* WorldProgress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();

	if (!LoadedExperience->bSupportsSaveRuntime && !bIsTitleWorld)
	{
		if (UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>(); Save && Save->HasPendingLoadForNextRuntime())
		{
			UE_LOG(LogTerExperience, Warning, TEXT("EXPERIENCE: '%s' does not support saves; cancelling queued load and continuing the progress session."), *GetNameSafe(LoadedExperience));
			Save->ClearPendingLoadForNextRuntime();
		}
	}
	if (WorldProgress && !bIsTitleWorld) WorldProgress->BeginGameplayRuntime();
	bGameplayRuntimeStarted = true;
	ReleaseStartupPlayers();
	UpdateRespawnInput();
	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (Save && Save->IsRuntimeLoadPending())
	{
		bStartPhaseAfterLoad = true;
		return;
	}
	StartGameplayPhase();
	if (bInLevelNewGameRequested)
	{
		GetWorld()->GetTimerManager().ClearTimer(InLevelGameplayPreparationTimer);
		FSimpleDelegate OnGameplayReady = MoveTemp(InLevelGameplayReady);
		OnGameplayReady.ExecuteIfBound();
	}
}

void ATerGameMode::StartGameplayPhase()
{
	if (UTerGamePhaseSubsystem* PhaseSubsystem = GetWorld()->GetSubsystem<UTerGamePhaseSubsystem>())
	{
		PhaseSubsystem->SetExperiencePhaseAbilities(LoadedExperience->PhaseAbilities);
		if (LoadedExperience->InitialPhaseAbility)
		{
			PhaseSubsystem->StartPhase(LoadedExperience->InitialPhaseAbility);
			return;
		}
	}

	// Temporary compatibility path while existing Experiences still use DA_TerPhase_* assets.
	if (UTerGameFlowSubsystem* FlowSubsystem = GetWorld()->GetSubsystem<UTerGameFlowSubsystem>())
	{
		FlowSubsystem->SetExperiencePhaseDefinitions(LoadedExperience->PhaseDefinitions);
		FlowSubsystem->TryStartPhase(TerGameTags::GamePhase_Ter_WaitingForPlayers);
	}
}
