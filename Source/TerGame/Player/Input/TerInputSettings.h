#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerInputSettings.generated.h"

class UTerInputConfig;

/** Project-wide input data that screens without a player pawn (main menu options) also need. */
UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter Input"))
class TERGAME_API UTerInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** The options key-binding list registers every DefaultMappings IMC of this config. Keep it the player controller's InputConfig. */
	UPROPERTY(Config, EditAnywhere, Category="Input")
	TSoftObjectPtr<const UTerInputConfig> PlayerInputConfig;
};
