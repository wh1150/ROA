// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "ModularGameMode.h"
#include "TerGameMode.generated.h"

class UTerExperienceDefinition;
class ATerPlayerState;
class APlayerController;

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

protected:
	void HandleMatchAssignmentIfNotExpectingOne();
	void OnMatchAssignmentGiven(FPrimaryAssetId ExperienceId, const FString& ExperienceIdSource);
	void OnExperienceLoaded(const UTerExperienceDefinition* Experience);
	void HandleSaveSectionBundleReady(ATerPlayerState* PlayerState);
	void RegisterSaveSectionBundle(ATerPlayerState* PlayerState);
	void TryStartGameplayRuntime();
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
};
