#pragma once

#include "GameFramework/GameUserSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerGameUserSettings.generated.h"

class USoundClass;
class USoundMix;

/** Per-user display and audio settings, saved together in GameUserSettings.ini. */
UCLASS(Config=GameUserSettings)
class TERGAME_API UTerGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()
public:
	virtual void SetToDefaults() override;
	virtual void ValidateSettings() override;
	void SanitizeAudioVolumes();
	void ApplyAudioSettings(UWorld* World);

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float MasterVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float MusicVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float EffectsVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float DialogueVolume = 1.f;

	UPROPERTY()
	TSoftObjectPtr<USoundMix> UserSoundMix = TSoftObjectPtr<USoundMix>(FSoftObjectPath(TEXT("/Game/Ter/Audio/UserSettings/SM_TerUserSettings.SM_TerUserSettings")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> MusicSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Audio/UserSettings/SC_TerMusic.SC_TerMusic")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> EffectsSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Audio/UserSettings/SC_TerEffects.SC_TerEffects")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> DialogueSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Audio/UserSettings/SC_TerDialogue.SC_TerDialogue")));
};

/** Re-applies saved volumes to each game world's audio device, including after travel. */
UCLASS()
class TERGAME_API UTerAudioSettingsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
