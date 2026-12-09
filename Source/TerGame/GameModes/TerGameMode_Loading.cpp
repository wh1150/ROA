#include "GameModes/TerGameMode.h"

#include "Cinematic/TerTitleSequenceDirector.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Character/TerCharacter.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameState.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "LoadingScreenManager.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Rest/TerRestCatalogSubsystem.h"

namespace TerGameMode_LoadingPrivate
{
	constexpr double CatalogWaitSeconds = 75.0;
	constexpr float InLevelPreparationPollInterval = 0.05f;
}

bool ATerGameMode::PrepareLoadingWorld(const UTerExperienceDefinition* Experience, FString& Reason, FString& Error)
{
	LoadedExperience = Experience;
	Reason = TEXT("Preparing required terrain and player placement");
	if (bIsTitleWorld)
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (PC && !PC->GetPawn() && !MustSpectate(PC))
			{
				TGuardValue<bool> PreparingGuard(bPreparingInitialPlayers, true);
				RestartPlayer(PC);
			}
		}
		bInitialWorldPrepared = true;
		return true;
	}
	bInitialWorldPreparation = true;
	if (!bTransitionSpawnHeld)
	{
		UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
		bTransitionSpawnHeld = Reset && Reset->BeginEnemySpawnHold(this);
		if (!bTransitionSpawnHeld) { Error = TEXT("Could not hold enemy spawning during initial world preparation."); return false; }
	}

	bool bHasPlayer = false;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || MustSpectate(PC)) continue;
		bHasPlayer = true;
		if (!PC->GetPawn())
		{
			TGuardValue<bool> PreparingGuard(bPreparingInitialPlayers, true);
			RestartPlayer(PC);
			if (!PC->GetPawn()) { Error = TEXT("Could not create the initial player pawn at PlayerStart."); return false; }
		}
		HoldStartupPlayer(Cast<ACharacter>(PC->GetPawn()));
		RegisterSaveSectionBundle(PC->GetPlayerState<ATerPlayerState>());
	}
	if (!bHasPlayer) { Reason = TEXT("Waiting for the local player controller"); return false; }
	if (!WaitForRestCatalog(Reason, Error))
	{
		return false;
	}

	// Experience and UI can become ready while the player and enemy spawning remain on hold.
	if (InLevelTitleDirector.IsValid() && !bInLevelNewGameRequested)
	{
		return true;
	}

	if (!PrepareSaveRuntime(Reason, Error))
	{
		return false;
	}

	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (bSaveRuntimeFailureLatched) { Error = TEXT("Initial save restoration or player placement failed."); return false; }
	if (!bInitialPlacementStarted && !IsPlayerTransitionPending() && !(Save && Save->IsRuntimeLoadPending()))
	{
		ATerPlayerController* Controller = Cast<ATerPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
		if (!BeginPlayerTransition(Controller, false))
		{
			Error = TEXT("Could not begin initial PlayerStart placement.");
			return false;
		}
	}
	const bool bInitialPlacementReady = bInitialPlacementSucceeded
		|| (bInitialPlacementStarted && IsPlayerTransitionPending()
			&& TransitionState == ETerPlayerTransitionState::WaitingForLoadingScreen
			&& !PlacementRequestId.IsValid());
	if ((Save && Save->IsRuntimeLoadPending()) || !bInitialPlacementReady)
	{
		const TCHAR* StreamingReason = GetPlayerWorldStreamingWaitReason();
		Reason = StreamingReason ? StreamingReason : TEXT("Waiting for covered player placement");
		return false;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ACharacter* Character = Cast<ACharacter>(It->Get()->GetPawn()))
		{
			HoldStartupPlayer(Character);
			if (!ValidateLoadingPlacement(Character, Character->GetActorTransform(), Error)) return false;
		}
	}
	bInitialWorldPrepared = true;
	return true;
}

bool ATerGameMode::RegisterInLevelTitle(ATerTitleSequenceDirector* Director)
{
	if (GetNetMode() != NM_Standalone || bIsTitleWorld || bSaveRuntimeOpened || bInitialPlacementStarted
		|| bInitialWorldPrepared || InLevelTitleDirector.IsValid() || !IsValid(Director) || Director->GetWorld() != GetWorld())
	{
		return false;
	}

	InLevelTitleDirector = Director;
	return true;
}

bool ATerGameMode::RequestInLevelNewGame(ATerTitleSequenceDirector* Director, FSimpleDelegate OnGameplayReady)
{
	if (!IsValid(Director) || Director != InLevelTitleDirector.Get() || bInLevelNewGameRequested
		|| !LoadedExperience || !IsExperienceLoaded() || bSaveRuntimeFailureLatched || GetWorld()->bIsTearingDown)
	{
		return false;
	}

	bInLevelNewGameRequested = true;
	InLevelGameplayReady = MoveTemp(OnGameplayReady);
	PollInLevelGameplayPreparation();
	return true;
}

void ATerGameMode::PollInLevelGameplayPreparation()
{
	FString Reason;
	FString Error;
	if (!bInitialWorldPrepared)
	{
		PrepareLoadingWorld(LoadedExperience, Reason, Error);
	}

	if (bSaveRuntimeFailureLatched || !Error.IsEmpty())
	{
		bSaveRuntimeFailureLatched = true;
		InLevelGameplayReady.Unbind();
		UE_LOG(LogTer, Error, TEXT("Could not start an in-level new game: %s. Returning to the title."),
			Error.IsEmpty() ? TEXT("Initial player placement failed") : *Error);
		GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ReturnToTitleAfterStartupFailure);
		return;
	}

	TryStartGameplayRuntime();
	if (!bGameplayRuntimeStarted)
	{
		GetWorldTimerManager().SetTimer(InLevelGameplayPreparationTimer, this, &ThisClass::PollInLevelGameplayPreparation,
			TerGameMode_LoadingPrivate::InLevelPreparationPollInterval, false);
	}
}

bool ATerGameMode::WaitForRestCatalog(FString& Reason, FString& Error)
{
	const UTerRestCatalogSubsystem* Catalog = GetGameInstance()->GetSubsystem<UTerRestCatalogSubsystem>();
	if (!Catalog)
	{
		Error = TEXT("Rest catalog service is unavailable.");
		return false;
	}
	if (Catalog->IsCatalogReady())
	{
		CatalogWaitDeadline = 0.0;
		return true;
	}

	if (CatalogWaitDeadline == 0.0)
	{
		CatalogWaitDeadline = FPlatformTime::Seconds() + TerGameMode_LoadingPrivate::CatalogWaitSeconds;
	}
	Reason = TEXT("Waiting for the rest catalog");
	if (FPlatformTime::Seconds() >= CatalogWaitDeadline)
	{
		Error = TEXT("Rest catalog preparation did not finish within 75 seconds.");
	}
	return false;
}

bool ATerGameMode::PrepareSaveRuntime(FString& Reason, FString& Error)
{
	if (!LoadedExperience->bSupportsSaveRuntime || bSaveRuntimeOpened) return true;
	ATerPlayerState* ReadyPlayerState = nullptr;
	if (ATerGameState* State = GetGameState<ATerGameState>())
	{
		for (APlayerState* PlayerState : State->PlayerArray)
		{
			ATerPlayerState* TerState = Cast<ATerPlayerState>(PlayerState);
			if (TerState && TerState->IsSaveSectionBundleReady()) { ReadyPlayerState = TerState; break; }
		}
	}
	if (!ReadyPlayerState) { Reason = TEXT("Waiting for player save sections"); return false; }
	UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
	UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!Save || !Progress || !Progress->RegisterSaveSection())
	{
		Error = TEXT("Could not initialize or restore the save runtime.");
		return false;
	}
	// Progress must resolve rest actors during restoration; enemy spawning remains held until reveal.
	Progress->BeginGameplayRuntime();
	if (!Save->BeginRuntime(ReadyPlayerState, bIsolateFromSaveData))
	{
		Error = TEXT("Could not restore the queued save.");
		return false;
	}
	bSaveRuntimeOpened = true;
	return true;
}

void ATerGameMode::HoldStartupPlayer(ACharacter* Character)
{
	if (!Character) return;
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!StartupMovementModes.Contains(Character)) StartupMovementModes.Add(Character, {uint8(Movement->MovementMode), Movement->CustomMovementMode});
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
}

void ATerGameMode::ReleaseStartupPlayers()
{
	for (const auto& Entry : StartupMovementModes)
	{
		if (ACharacter* Character = Entry.Key.Get())
		{
			// A restored seated session owns its movement mode until its stand-up animation finishes.
			if (!UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Character))) Character->GetCharacterMovement()->SetMovementMode(EMovementMode(Entry.Value.Key), Entry.Value.Value);
		}
	}
	StartupMovementModes.Reset();
	bInitialWorldPreparation = false;
	if (bTransitionSpawnHeld && !IsPlayerTransitionPending())
	{
		bTransitionSpawnHeld = false;
		GetWorld()->GetSubsystem<UTerWorldResetSubsystem>()->EndEnemySpawnHold(this, true);
	}
}

bool ATerGameMode::ValidateLoadingPlacement(ACharacter* Character, const FTransform& Transform, FString& Error) const
{
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerLoadingPlacement), false, Character);
	TArray<AActor*> Attached;
	Character->GetAttachedActors(Attached, false, true);
	Params.AddIgnoredActors(Attached);
	// A restored seated session may overlap furniture, including attached/child actors.
	if (IsPlayerTransitionPending() && TransitionPawn.Get() == Character && bTransitionWantsSeat
		&& TransitionRestPoint.IsValid()
		&& UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Character)))
	{
		TArray<AActor*> Furniture;
		UTerInteractionAction_Rest::GetRestCollisionActors(TransitionRestPoint.Get(), Furniture);
		Params.AddIgnoredActors(Furniture);
	}

	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(FMath::Max(1.f, Capsule->GetScaledCapsuleRadius() - 2.f), FMath::Max(1.f, Capsule->GetScaledCapsuleHalfHeight() - 2.f));
	const FVector Location = Transform.GetLocation();
	if (GetWorld()->OverlapBlockingTestByChannel(Location, Transform.GetRotation(), Capsule->GetCollisionObjectType(), Shape, Params, Responses))
	{
		Error = FString::Printf(TEXT("Player capsule overlaps blocking terrain at %s."), *Location.ToString());
		return false;
	}
	FHitResult Floor;
	if (!GetWorld()->SweepSingleByChannel(Floor, Location, Location - FVector(0, 0, 500), Transform.GetRotation(), Capsule->GetCollisionObjectType(), Shape, Params, Responses) || !Movement->IsWalkable(Floor))
	{
		Error = FString::Printf(TEXT("No walkable collision below player placement %s."), *Location.ToString());
		return false;
	}
	return true;
}

void ATerGameMode::HandleLoadingScreenVisibilityChanged(bool bVisible)
{
	if (!bVisible && GetWorld()) GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TryStartGameplayRuntime);
}
