// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "ModularGameMode.h"
#include "TerGameMode.generated.h"

class UTerExperienceDefinition;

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

protected:
	void HandleMatchAssignmentIfNotExpectingOne();
	void OnMatchAssignmentGiven(FPrimaryAssetId ExperienceId, const FString& ExperienceIdSource);
	void OnExperienceLoaded(const UTerExperienceDefinition* Experience);
	FPrimaryAssetId GetExperienceForCurrentWorld() const;
	bool IsExperienceRegistered(const FPrimaryAssetId& ExperienceId) const;


	/** Compatibility fallback for maps that do not yet select an Experience in World Settings. */
	UPROPERTY(Config, EditDefaultsOnly, Category="Ter|Experience")
	FPrimaryAssetId DefaultExperience;
};
