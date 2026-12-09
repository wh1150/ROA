#pragma once

#include "GameFramework/GameUserSettings.h"
#include "Scalability.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerGameUserSettings.generated.h"

class USoundClass;
class USoundMix;
class UTerGameplayAudioMixData;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerGraphicsMode : uint8
{
	Low,
	Medium,
	High,
	Custom
};

UENUM(BlueprintType)
enum class ETerLockOnMouseSwitchMode : uint8
{
	MouseMove,
	Wheel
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
	/** Adds audio settings assets that are not resident yet to the async preload list. */
	void GetAudioPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const;
	/** Resolves asynchronously loaded audio settings assets into strong references. */
	void CacheAudioAssets();
	void SanitizeInputSettings();
	UFUNCTION(BlueprintPure, Category="Ter|Input")
	ETerLockOnMouseSwitchMode GetLockOnMouseSwitchMode() const;
	UFUNCTION(BlueprintCallable, Category="Ter|Input")
	void SetLockOnMouseSwitchMode(ETerLockOnMouseSwitchMode NewMode);
	void ApplyAudioSettings(UWorld* World);
	USoundClass* GetDialogueSoundClass();
	void ApplyGraphicsMode(ETerGraphicsMode Mode);
	float GetEffectiveVibrationIntensity() const;
	/**
	 * Sets the display gamma of every game viewport. GEngine->DisplayGamma is shared with the editor viewports,
	 * so brightness is a per-viewport override that only the game's own viewport renders with.
	 */
	static void ApplyDisplayGamma(float Gamma);

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Settings")
	int32 SettingsVersion = 1;

	UPROPERTY(Config, BlueprintReadOnly, Category="Ter|Display")
	ETerGraphicsMode GraphicsMode = ETerGraphicsMode::High;

	/** Display gamma applied to the game viewport (see ApplyDisplayGamma). */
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
	ETerLockOnMouseSwitchMode LockOnMouseSwitchMode = ETerLockOnMouseSwitchMode::Wheel;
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
	TSoftObjectPtr<USoundMix> UserSoundMix = TSoftObjectPtr<USoundMix>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SM_TerUserSettings.SM_TerUserSettings")));
	/** Parent of the music/effects/dialogue classes; MasterVolume scales it and, through it, all three. */
	UPROPERTY()
	TSoftObjectPtr<USoundClass> MasterSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SC_TerMaster.SC_TerMaster")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> MusicSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SC_TerMusic.SC_TerMusic")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> EffectsSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SC_TerEffects.SC_TerEffects")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> AmbientSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SC_TerAmbient.SC_TerAmbient")));
	UPROPERTY()
	TSoftObjectPtr<USoundClass> DialogueSoundClass = TSoftObjectPtr<USoundClass>(FSoftObjectPath(TEXT("/Game/Ter/Sound/UserSettings/SC_TerDialogue.SC_TerDialogue")));

private:
	UPROPERTY(Transient)
	TObjectPtr<USoundMix> CachedUserSoundMix;
	UPROPERTY(Transient)
	TObjectPtr<USoundClass> CachedMasterSoundClass;
	UPROPERTY(Transient)
	TObjectPtr<USoundClass> CachedMusicSoundClass;
	UPROPERTY(Transient)
	TObjectPtr<USoundClass> CachedEffectsSoundClass;
	UPROPERTY(Transient)
	TObjectPtr<USoundClass> CachedDialogueSoundClass;
};

/** Re-applies saved volumes to each game world's audio device and the brightness to its viewport, including after travel. */
UCLASS()
class TERGAME_API UTerAudioSettingsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	void SetGameplayAudioState(bool bAttenuateMusic, bool bFilterWorldAudio, bool bRestActive = false);

private:
	void BeginAudioAssetPreload();
	void HandleAudioAssetsLoaded();
	void ApplyGameplayAudioState();

	UPROPERTY(Transient)
	TObjectPtr<UTerGameplayAudioMixData> GameplayAudioMixData;
	UPROPERTY(Transient)
	TObjectPtr<USoundMix> NonCombatMusicMix;
	UPROPERTY(Transient)
	TObjectPtr<USoundMix> RestMusicMix;
	UPROPERTY(Transient)
	TObjectPtr<USoundMix> MenuAudioMix;
	TSharedPtr<FStreamableHandle> AudioLoadHandle;
	bool bWorldHasBegunPlay = false;
	bool bWantsNonCombatMusicMix = false;
	bool bWantsRestMusicMix = false;
	bool bWantsMenuAudioMix = false;
	bool bNonCombatMusicMixActive = false;
	bool bRestMusicMixActive = false;
	bool bMenuAudioMixActive = false;
};

/**
 * Keeps play-in-editor from changing the editor itself. PIE shares scalability and the culture with the editor,
 * so the editor's quality levels are captured when a PIE game instance starts and restored when it ends, and the
 * language is previewed through the editor's game localization preview instead of switching (and saving) the
 * editor culture. Outside the editor these helpers apply settings directly. Brightness never touches the editor
 * because it is applied per game viewport.
 */
UCLASS()
class TERGAME_API UTerPIESettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Culture the game text uses: the PIE preview culture in the editor, the current culture in a game. */
	static FString GetGameCulture(const UObject* WorldContextObject);
	/** Switches the game language; in the editor this only previews game text for the PIE session. */
	static void ApplyGameCulture(const UObject* WorldContextObject, const FString& Culture);

private:
	bool bCapturedEditorState = false;
	Scalability::FQualityLevels EditorQualityLevels;
	FString PreviewCulture;
};
