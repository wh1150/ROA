#pragma once

#include "Engine/DataAsset.h"
#include "TerGameplayAudioMixData.generated.h"

/** Authoring values for the local combat, menu, and rest audio mixes. */
UCLASS(BlueprintType)
class TERGAME_API UTerGameplayAudioMixData : public UDataAsset
{
	GENERATED_BODY()

public:
	virtual void Serialize(FArchive& Ar) override;

	/** Multiplies the player's music volume during exploration. */
	UPROPERTY(EditAnywhere, Category = "Music Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NonCombatMusicVolumeMultiplier = 0.70f;

	/** Multiplies the player's music volume while resting. Takes precedence over the noncombat multiplier. */
	UPROPERTY(EditAnywhere, Category = "Music Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RestMusicVolumeMultiplier = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Music Volume", meta = (DisplayName = "Music Volume Fade In", ClampMin = "0.0", Units = "s"))
	float MusicVolumeFadeSeconds = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Music Volume", meta = (DisplayName = "Music Volume Fade Out", ClampMin = "0.0", Units = "s"))
	float MusicVolumeFadeOutSeconds = 0.25f;

	/** World playback-rate multiplier applied while a gameplay menu is open or the player is resting. */
	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (DisplayName = "World Playback Speed", ClampMin = "0.01", ClampMax = "8.0", UIMin = "0.5", UIMax = "1.5"))
	float PlaybackSpeed = 0.9f;

	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float MusicLowPassFrequency = 1400.0f;

	/** Low-pass cutoff for world sound effects. */
	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float EffectsLowPassFrequency = 900.0f;

	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float AmbienceLowPassFrequency = 900.0f;

	/** Time to apply the menu and rest audio effect. */
	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (DisplayName = "Filter Fade In", ClampMin = "0.0", Units = "s"))
	float MenuFilterFadeSeconds = 0.2f;

	/** Time to restore the regular gameplay audio. */
	UPROPERTY(EditAnywhere, Category = "Menu and Rest", meta = (DisplayName = "Filter Fade Out", ClampMin = "0.0", Units = "s"))
	float MenuFilterFadeOutSeconds = 0.2f;
};
