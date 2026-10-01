// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/WorldSettings.h"

#include "TerWorldSettings.generated.h"

class UTerExperienceDefinition;

/** Stores the Experience selected by the map that owns this WorldSettings instance. */
UCLASS()
class TERGAME_API ATerWorldSettings : public AWorldSettings
{
	GENERATED_BODY()

public:
	/** Resolves this map's Experience class to its registered Primary Asset ID. */
	FPrimaryAssetId GetDefaultGameplayExperience() const;

protected:
	/** Experience loaded when this map is opened, unless the GameMode supplies a fallback. */
	UPROPERTY(EditDefaultsOnly, Category = GameMode)
	TSoftClassPtr<UTerExperienceDefinition> DefaultGameplayExperience;
};
