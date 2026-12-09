// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "ModularGameMode.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerRespawnTypes.h"
#include "TerGameMode.generated.h"

class UTerExperienceDefinition;
struct FTerRestPlacement;
class ATerPlayerState;
class APlayerController;
class ATerPlayerController;
class ATerTitleSequenceDirector;
class ATerCharacter;
class ACharacter;
class UTerPlayerAbilitySystemComponent;
struct FTerSaveOperationCompletedMessage;

/**
 * Ter GameMode that selects the configured primary Experience asset and
 * exposes the Ter GameState owning the runtime loading components.
 */
UCLASS(Config=Game)
class TERGAME_API ATerGameMode : public AModularGameModeBase
{
	GENERATED_BODY()

public:
	ATerGameMode(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	bool RequestPlayerRespawn(ATerPlayerController* Controller);
	bool RequestPlayerRespawnFromInput(ATerPlayerController* Controller);
	void SetDeathOutcome(ETerDeathOutcome NewOutcome);
	ETerDeathOutcome GetDeathOutcome() const;
	bool IsRespawnInputReadyFor(const ATerPlayerController* Controller) const
	{
		return bRespawnInputReady && RespawnInputController.Get() == Controller;
	}
	void UpdateRespawnInput();
	void CancelPlayerTransition(ATerPlayerController* Controller);
	void NotifyTransitionPawnChanging(ATerPlayerController* Controller);
	bool IsPlayerTransitionPending() const;
	bool CanStartPlayerLoad() const;
	ETerPlayerTransitionState GetPlayerTransitionState() const { return TransitionState; }
	bool PrepareLoadingWorld(const UTerExperienceDefinition* Experience, FString& Reason, FString& Error);
	bool ValidateLoadingPlacement(ACharacter* Character, const FTransform& Transform, FString& Error) const;
	bool RegisterInLevelTitle(ATerTitleSequenceDirector* Director);
	bool RequestInLevelNewGame(ATerTitleSequenceDirector* Director, FSimpleDelegate OnGameplayReady);

protected:
	void HandleMatchAssignmentIfNotExpectingOne();
	void OnMatchAssignmentGiven(FPrimaryAssetId ExperienceId, const FString& ExperienceIdSource);
	void OnExperienceLoaded(const UTerExperienceDefinition* Experience);
	void HandleSaveSectionBundleReady(ATerPlayerState* PlayerState);
	void RegisterSaveSectionBundle(ATerPlayerState* PlayerState);
	void TryStartGameplayRuntime();
	void StartGameplayPhase();
	FPrimaryAssetId GetExperienceForCurrentWorld() const;
	bool IsExperienceRegistered(const FPrimaryAssetId& ExperienceId) const;
	bool IsExperienceLoaded() const;


	/** Compatibility fallback for maps that do not yet select an Experience in World Settings. */
	UPROPERTY(Config, EditDefaultsOnly, Category="Ter|Experience")
	FPrimaryAssetId DefaultExperience;

	/** The session neither loads a queued save nor writes any save (for example, the boss challenge). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Save", meta=(DisplayName="Isolate From Save Data"))
	bool bIsolateFromSaveData = false;

	const UTerExperienceDefinition* LoadedExperience = nullptr;
	bool bGameplayRuntimeStarted = false;
	bool bSaveRuntimeFailureLatched = false;
	bool bIsTitleWorld = false;

private:
	friend class FTerLoadingPlacementTest;
	friend class UTerExperienceManagerComponent;
	UFUNCTION()
	void HandlePendingLoadFailed(const FString& SlotName);
	void ReturnToTitleAfterStartupFailure();
	void PollInLevelGameplayPreparation();
	bool bPendingLoadFailureTravelRequested = false;
	bool PrepareSaveRuntime(FString& Reason, FString& Error);
	bool WaitForRestCatalog(FString& Reason, FString& Error);
	void HoldStartupPlayer(ACharacter* Character);
	void ReleaseStartupPlayers();
	void HandleLoadingScreenVisibilityChanged(bool bVisible);
	FDelegateHandle LoadingVisibilityHandle;
	bool bPreparingInitialPlayers = false;
	bool bInitialWorldPreparation = false;
	bool bInitialWorldPrepared = false;
	bool bInitialPlacementStarted = false;
	bool bInitialPlacementSucceeded = false;
	bool bSaveRuntimeOpened = false;
	TWeakObjectPtr<ATerTitleSequenceDirector> InLevelTitleDirector;
	FTimerHandle InLevelGameplayPreparationTimer;
	FSimpleDelegate InLevelGameplayReady;
	bool bInLevelNewGameRequested = false;
	TMap<TWeakObjectPtr<ACharacter>, TPair<uint8, uint8>> StartupMovementModes;
	double CatalogWaitDeadline = 0.0;
	void RegisterRespawnInput(ATerPlayerState* PlayerState);
	void UnregisterRespawnInput();
	void HandleRespawnInputDeadChanged(FGameplayTag Tag, int32 Count);
	void CancelRespawnInput();
	void HandleRespawnInputDelayElapsed();
	void SetRespawnInputReady(bool bReady);
	UFUNCTION()
	void HandleRespawnInputControllerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void BeginDeathReturnToTitle(ATerPlayerController* Controller);
	void HandleDeathReturnToTitleFade(FGameplayTag Channel, const FTerScreenFadeMessage& Message);
	void CompleteDeathReturnToTitle(const TCHAR* FadeFailure);
	void ClearDeathReturnToTitle();
	ETerDeathOutcome DeathOutcome = ETerDeathOutcome::Respawn;
	TWeakObjectPtr<ATerPlayerController> DeathReturnToTitleController;
	TSoftObjectPtr<UWorld> DeathReturnToTitleMap;
	FGameplayMessageListenerHandle DeathReturnToTitleFadeListener;
	FTSTicker::FDelegateHandle DeathReturnToTitleTimeout;
	bool bHandlingDeathReturnToTitle = false;
	bool bDeathReturnToTitleFallback = false;
	TWeakObjectPtr<UTerPlayerAbilitySystemComponent> RespawnInputASC;
	TWeakObjectPtr<ATerPlayerController> RespawnInputController;
	FDelegateHandle RespawnInputDeadHandle;
	FTimerHandle RespawnInputTimer;
	bool bRespawnInputReady = false;
	bool bRespawnInputDelayElapsed = false;
	bool bRespawnInputPawnChanged = false;
	bool bRespawnRequestInProgress = false;
	bool bRespawnInputShuttingDown = false;
	// Retain serialized names so existing GameMode Blueprint overrides survive D50's change.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(DisplayName="Respawn Input Enabled"))
	bool bAutoRespawnEnabled = true;
	/** World-time delay before accepting respawn input; pauses with the game. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(ClampMin="0.0", Units="s", DisplayName="Respawn Input Delay"))
	float AutoRespawnDelay = 3.0f;

	void HandleRuntimeLoadStarted();
	void HandleSaveSectionsApplied();
	void HandlePlayerLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	bool BeginPlayerTransition(ATerPlayerController* Controller, bool bFromLoad);
	bool TickPlayerTransition(float DeltaTime);
	const TCHAR* GetPlayerWorldStreamingWaitReason() const;
	bool ResolvePlayerStartLocation(ATerPlayerController* Controller, FTransform& OutTransform, bool bUsePlayerStart);
	bool ResolveTransitionRestPlacement(FTransform& OutTransform, AActor*& OutRestPoint, FTerRestPlacement& OutRestPlacement);
	bool PrepareTransitionPlayer(FTransform Transform, AActor* RestPoint, const FTerRestPlacement& RestPlacement);
	void BeginTransitionWorldRestore();
	void HandleTransitionWorldRestored(FGuid RestorationId, bool bSuccess, FText Error);
	/** Asks WorldStreaming to make the space around the start location resident before the player is placed there. */
	void BeginTransitionPlacement(bool bUsePlayerStart = false);
	/** Advances the placement from the transition ticker. Returns false when it ended the player transition. */
	bool TickTransitionPlacement();
	void EndTransitionPlacement();
	FGuid PlacementRequestId;
	FGuid PlacementRestId;
	FTransform PlacementTransform;
	FVector PlacementLocation = FVector::ZeroVector;
	double PlacementWaitDeadline = 0.0;
	double PlayerWorldStreamingWaitStartedAt = 0.0;
	uint64 PlacementAttemptFrame = 0;
	bool bPlacementAttempted = false;
	bool bPlacementCommitRejected = false;
	FDelegateHandle WorldRestoreHandle;
	FGuid ExpectedWorldRestore;
	uint32 WorldRestoreSerial = 0;
	bool bTransitionWorldRestoreFailed = false;
	void FinishPlayerTransition(bool bSuccess);
	void SetPlayerTransitionState(ETerPlayerTransitionState State);
	FTSTicker::FDelegateHandle PlayerTransitionTicker;
	FDelegateHandle LoadStartedHandle;
	FDelegateHandle SectionsAppliedHandle;
	FGameplayMessageListenerHandle PlayerLoadListener;
	TWeakObjectPtr<ATerPlayerController> TransitionController;
	TWeakObjectPtr<APawn> TransitionPawn;
	TWeakObjectPtr<AActor> TransitionRestPoint;
	ETerPlayerTransitionState TransitionState = ETerPlayerTransitionState::Idle;
	uint64 TransitionCoveredFrame = 0;
	uint32 TransitionSerial = 0;
	bool bTransitionFromLoad = false;
	bool bTransitionInitialPlacement = false;
	bool bTransitionPreparesInitialWorld = false;
	bool bTransitionLoadApplied = false;
	bool bTransitionReplacingPawn = false;
	bool bTransitionFinishing = false;
	bool bTransitionSpawnHeld = false;
	bool bTransitionWantsSeat = false;
	bool bTransitionOwnsFade = false;
	bool bStartPhaseAfterLoad = false;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(ClampMin="0.0"))
	float RespawnFadeOutDuration = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(ClampMin="0.0"))
	float RespawnFadeInDuration = 0.5f;
};
