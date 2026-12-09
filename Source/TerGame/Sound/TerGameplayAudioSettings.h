#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerGameplayAudioSettings.generated.h"

class UTerGameplayAudioMixData;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ter Gameplay Audio"))
class TERGAME_API UTerGameplayAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Audio mix settings for gameplay. In PIE, edits apply when starting a new session. */
	UPROPERTY(Config, EditAnywhere, Category = "Audio Mix")
	TSoftObjectPtr<UTerGameplayAudioMixData> AudioMixData;
};
