// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "ModularGameMode.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerRespawnTypes.h"
#include "TerGameMode.generated.h"

class UTerExperienceDefinition;
class ATerPlayerState;
class APlayerController;
class ATerPlayerController;
class ATerCharacter;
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
	void CancelPlayerTransition(ATerPlayerController* Controller);
	void NotifyTransitionPawnChanging(ATerPlayerController* Controller);
	bool IsPlayerTransitionPending() const;
	bool CanStartPlayerLoad() const;
	ETerPlayerTransitionState GetPlayerTransitionState() const { return TransitionState; }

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

	const UTerExperienceDefinition* LoadedExperience = nullptr;
	bool bGameplayRuntimeStarted = false;
	bool bSaveRuntimeFailureLatched = false;
	bool bLoggedSaveRuntimeWait = false;
	bool bIsTitleWorld = false;

private:
	void HandleRuntimeLoadStarted();
	void HandleSaveSectionsApplied();
	void HandlePlayerLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	bool BeginPlayerTransition(ATerPlayerController* Controller, bool bFromLoad);
	bool TickPlayerTransition(float DeltaTime);
	bool ResolvePlayerStartLocation(ATerPlayerController* Controller, FTransform& OutTransform, AActor*& OutRestPoint);
	bool PrepareTransitionPlayer();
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
	double TransitionDeadline = 0.0;
	uint64 TransitionCoveredFrame = 0;
	uint32 TransitionSerial = 0;
	bool bTransitionFromLoad = false;
	bool bTransitionLoadApplied = false;
	bool bTransitionReplacingPawn = false;
	bool bTransitionFinishing = false;
	bool bTransitionSpawnHeld = false;
	bool bTransitionWantsSeat = false;
	bool bStartPhaseAfterLoad = false;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(ClampMin="0.0"))
	float RespawnFadeOutDuration = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Respawn", meta=(ClampMin="0.0"))
	float RespawnFadeInDuration = 0.5f;
};
