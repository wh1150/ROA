#pragma once

#include "GameFramework/GameUserSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerGameUserSettings.generated.h"

class USoundClass;
class USoundMix;

/** Extra chord metadata that Enhanced Input's single-key user profile does not persist. */
USTRUCT()
struct FTerInputChordBinding
{
	GENERATED_BODY()

	UPROPERTY(Config)
	FName MappingName;
	UPROPERTY(Config)
	int32 MappingSlot = 0;
	UPROPERTY(Config)
	bool bGamepad = false;
	UPROPERTY(Config)
	FKey BaseKey;
	UPROPERTY(Config)
	TArray<FKey> Modifiers;
};

UENUM(BlueprintType)
enum class ETerGraphicsMode : uint8
{
	Low,
	Medium,
	High,
	Custom
};

/** Per-user display and audio settings, saved together in GameUserSettings.ini. */
UCLASS(Config=GameUserSettings)
class TERGAME_API UTerGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()
public:
	virtual void SetToDefaults() override;
	virtual void ValidateSettings() override;
	virtual void ApplyNonResolutionSettings() override;
	void SanitizeDisplaySettings();
	void SanitizeCameraSettings();
	/** Moves the game window to the saved monitor. Returns false when the monitor is unavailable. */
	bool ApplyMonitorSelection() const;
	/** Switches the world's audio mixer to the saved output device (empty = system default). */
	void ApplyAudioOutputDevice(UWorld* World) const;
	void SanitizeAudioVolumes();
	void SanitizeInputSettings();
	void ApplyAudioSettings(UWorld* World);
	void ApplyGraphicsMode(ETerGraphicsMode Mode);
	float GetEffectiveVibrationIntensity() const;
	const FTerInputChordBinding* FindInputChordBinding(FName MappingName, int32 MappingSlot, bool bGamepad) const;
	void SetInputChordBinding(FName MappingName, int32 MappingSlot, bool bGamepad, FKey BaseKey, const TArray<FKey>& Modifiers);
	void RemoveInputChordBinding(FName MappingName, int32 MappingSlot, bool bGamepad);
	void ClearInputChordBindings();
	static FKey GetChordPlaceholderKey(bool bGamepad);

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Settings")
	int32 SettingsVersion = 1;

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Display")
	ETerGraphicsMode GraphicsMode = ETerGraphicsMode::High;

	/** Display gamma written to GEngine->DisplayGamma. */
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Display")
	float Brightness = 2.2f;
	/** Index into FDisplayMetrics::MonitorInfo. INDEX_NONE keeps the window where the OS placed it. */
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Display")
	int32 MonitorIndex = INDEX_NONE;

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float MasterVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float MusicVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float EffectsVolume = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	float DialogueVolume = 1.f;
	/** Audio mixer output device id. Empty follows the system default device. */
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Audio")
	FString AudioOutputDeviceId;

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	float MouseSensitivity = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	float GamepadSensitivity = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	float GamepadDeadZone = 0.15f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	bool bInvertLookX = false;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	bool bInvertLookY = false;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	bool bVibrationEnabled = true;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Input")
	float VibrationIntensity = 1.f;
	UPROPERTY(Config)
	TArray<FTerInputChordBinding> InputChordBindings;

	/** Horizontal/vertical camera rotation speed, multiplied with the device sensitivity. */
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Camera")
	float LookSpeedX = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Camera")
	float LookSpeedY = 1.f;
	/** Stored only. The shoulder camera does not read user distance or zoom settings yet. */
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Camera")
	float CameraDefaultDistance = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Camera")
	float CameraCombatDistance = 1.f;
	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Camera")
	float CameraZoomSpeed = 1.f;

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
