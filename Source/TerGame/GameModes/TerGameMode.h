// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "ModularGameMode.h"
#include "TerGameMode.generated.h"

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

	virtual void InitGameState() override;

protected:
	UPROPERTY(Config, EditDefaultsOnly, Category="Ter|Experience")
	FPrimaryAssetId DefaultExperience;
};
