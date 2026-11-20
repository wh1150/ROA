#include "UI/FrontEnd/TerGameUserSettings.h"

#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StreamableManager.h"
#include "Slate/SceneViewport.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Widgets/SWindow.h"
#include "Engine/GameInstance.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetInternationalizationLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "InputCoreTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameUserSettings)

namespace
{
	float ValidVolume(float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 1.f; }
	float ValidRange(float Value, float Minimum, float Maximum, float Fallback)
	{ return FMath::IsFinite(Value) ? FMath::Clamp(Value, Minimum, Maximum) : Fallback; }}

void UTerGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	SettingsVersion = 1;
	GraphicsMode = ETerGraphicsMode::High;
	Brightness = 2.2f;
	MonitorIndex = INDEX_NONE;
	AudioOutputDeviceId.Reset();
	LookSpeedX = LookSpeedY = 1.f;
	CameraDefaultDistance = CameraCombatDistance = CameraZoomSpeed = 1.f;
	MasterVolume = MusicVolume = EffectsVolume = DialogueVolume = 1.f;
	MouseSensitivity = GamepadSensitivity = VibrationIntensity = 1.f;
	LockOnMouseSwitchMode = ETerLockOnMouseSwitchMode::Wheel;
	GamepadDeadZone = 0.15f;
	bInvertLookX = bInvertLookY = false;
	bVibrationEnabled = true;
}

void UTerGameUserSettings::ValidateSettings()
{
	Super::ValidateSettings();
	SanitizeAudioVolumes();
	SanitizeInputSettings();
	SanitizeDisplaySettings();
	SanitizeCameraSettings();
	if (SettingsVersion < 1) { SettingsVersion = 1; }
	if (GraphicsMode > ETerGraphicsMode::Custom) { GraphicsMode = ETerGraphicsMode::High; }
}

void UTerGameUserSettings::SanitizeDisplaySettings()
{
	Brightness = ValidRange(Brightness, 1.7f, 2.7f, 2.2f);
	if (MonitorIndex < INDEX_NONE) { MonitorIndex = INDEX_NONE; }
}

void UTerGameUserSettings::SanitizeCameraSettings()
{
	LookSpeedX = ValidRange(LookSpeedX, 0.25f, 1.75f, 1.f);
	LookSpeedY = ValidRange(LookSpeedY, 0.25f, 1.75f, 1.f);
	CameraDefaultDistance = ValidRange(CameraDefaultDistance, 0.5f, 1.5f, 1.f);
	CameraCombatDistance = ValidRange(CameraCombatDistance, 0.5f, 1.5f, 1.f);
	CameraZoomSpeed = ValidRange(CameraZoomSpeed, 0.5f, 1.5f, 1.f);
}

void UTerGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	SanitizeDisplaySettings();
	ApplyDisplayGamma(Brightness);
}

void UTerGameUserSettings::ApplyDisplayGamma(const float Gamma)
{
	if (!GEngine) { return; }
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType != EWorldType::Game && Context.WorldType != EWorldType::PIE) { continue; }
		if (FSceneViewport* Viewport = Context.GameViewport ? Context.GameViewport->GetGameViewport() : nullptr)
		{
			Viewport->SetGammaOverride(Gamma);
		}
	}
}

bool UTerGameUserSettings::ApplyMonitorSelection() const
{
	if (MonitorIndex == INDEX_NONE || !FSlateApplication::IsInitialized() || !GEngine || !GEngine->GameViewport) { return false; }
	const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	if (!Window.IsValid() || !Metrics.MonitorInfo.IsValidIndex(MonitorIndex)) { return false; }
	const FPlatformRect& WorkArea = Metrics.MonitorInfo[MonitorIndex].WorkArea;
	const FVector2D Size = Window->GetSizeInScreen();
	const FVector2D AreaSize(WorkArea.Right - WorkArea.Left, WorkArea.Bottom - WorkArea.Top);
	const FVector2D Position = FVector2D(WorkArea.Left, WorkArea.Top) + ((AreaSize - Size) * 0.5f).ComponentMax(FVector2D::ZeroVector);
	Window->MoveWindowTo(Position);
	return true;
}

void UTerGameUserSettings::ApplyAudioOutputDevice(UWorld* World) const
{
	if (!World || World->GetNetMode() == NM_DedicatedServer || AudioOutputDeviceId.IsEmpty()) { return; }
	UAudioMixerBlueprintLibrary::SwapAudioOutputDevice(World, AudioOutputDeviceId, FOnCompletedDeviceSwap());
}

void UTerGameUserSettings::SanitizeInputSettings()
{
	MouseSensitivity = ValidRange(MouseSensitivity, 0.25f, 3.f, 1.f);
	GamepadSensitivity = ValidRange(GamepadSensitivity, 0.25f, 3.f, 1.f);
	GamepadDeadZone = ValidRange(GamepadDeadZone, 0.f, 0.5f, 0.15f);
	VibrationIntensity = ValidRange(VibrationIntensity, 0.f, 1.f, 1.f);
	if (LockOnMouseSwitchMode != ETerLockOnMouseSwitchMode::MouseMove
		&& LockOnMouseSwitchMode != ETerLockOnMouseSwitchMode::Wheel)
	{
		LockOnMouseSwitchMode = ETerLockOnMouseSwitchMode::Wheel;
	}
}

ETerLockOnMouseSwitchMode UTerGameUserSettings::GetLockOnMouseSwitchMode() const
{
	return LockOnMouseSwitchMode;
}

void UTerGameUserSettings::SetLockOnMouseSwitchMode(ETerLockOnMouseSwitchMode NewMode)
{
	LockOnMouseSwitchMode = NewMode;
	SanitizeInputSettings();
}

void UTerGameUserSettings::ApplyGraphicsMode(const ETerGraphicsMode Mode)
{
	GraphicsMode = Mode;
	switch (Mode)
	{
	case ETerGraphicsMode::Low:
		SetOverallScalabilityLevel(1); break;
	case ETerGraphicsMode::Medium:
		SetOverallScalabilityLevel(2); break;
	case ETerGraphicsMode::High:
		SetOverallScalabilityLevel(3); break;
	case ETerGraphicsMode::Custom:
	default:
		break;
	}
}

float UTerGameUserSettings::GetEffectiveVibrationIntensity() const
{
	return bVibrationEnabled ? ValidVolume(VibrationIntensity) : 0.f;
}

void UTerGameUserSettings::SanitizeAudioVolumes()
{
	MasterVolume = ValidVolume(MasterVolume); MusicVolume = ValidVolume(MusicVolume);
	EffectsVolume = ValidVolume(EffectsVolume); DialogueVolume = ValidVolume(DialogueVolume);
}

void UTerGameUserSettings::GetAudioPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	const auto AddIfNeeded = [&OutPaths](const auto& Asset)
	{
		if (!Asset.IsNull() && !Asset.IsValid()) { OutPaths.AddUnique(Asset.ToSoftObjectPath()); }
	};
	AddIfNeeded(UserSoundMix);
	AddIfNeeded(MasterSoundClass);
	AddIfNeeded(MusicSoundClass);
	AddIfNeeded(EffectsSoundClass);
	AddIfNeeded(DialogueSoundClass);
}

void UTerGameUserSettings::CacheAudioAssets()
{
	CachedUserSoundMix = UserSoundMix.Get();
	CachedMasterSoundClass = MasterSoundClass.Get();
	CachedMusicSoundClass = MusicSoundClass.Get();
	CachedEffectsSoundClass = EffectsSoundClass.Get();
	CachedDialogueSoundClass = DialogueSoundClass.Get();
}

void UTerGameUserSettings::ApplyAudioSettings(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) { return; }
	CacheAudioAssets();
	USoundMix* Mix = CachedUserSoundMix;
	if (!Mix) { return; }
	UGameplayStatics::SetBaseSoundMix(World, Mix);
	const auto Apply = [&](USoundClass* SoundClass, float Volume)
	{
		if (SoundClass)
		{ UGameplayStatics::SetSoundMixClassOverride(World, Mix, SoundClass, ValidVolume(Volume), 1.f, 0.f, true); }
	};
	// Master applies to SC_TerMaster and its children; class overrides multiply, so music = master x music.
	Apply(CachedMasterSoundClass, MasterVolume);
	Apply(CachedMusicSoundClass, MusicVolume);
	Apply(CachedEffectsSoundClass, EffectsVolume);
	Apply(CachedDialogueSoundClass, DialogueVolume);
}

USoundClass* UTerGameUserSettings::GetDialogueSoundClass()
{
	CacheAudioAssets();
	return CachedDialogueSoundClass;
}

bool UTerAudioSettingsSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{ return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

void UTerAudioSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BeginAudioAssetPreload();
}

void UTerAudioSettingsSubsystem::Deinitialize()
{
	if (AudioLoadHandle.IsValid() && !AudioLoadHandle->HasLoadCompleted()) { AudioLoadHandle->CancelHandle(); }
	AudioLoadHandle.Reset();
	bWorldHasBegunPlay = false;
	Super::Deinitialize();
}

void UTerAudioSettingsSubsystem::BeginAudioAssetPreload()
{
	auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	if (!Settings) { return; }
	TArray<FSoftObjectPath> Paths;
	Settings->GetAudioPreloadPaths(Paths);
	if (Paths.IsEmpty())
	{
		HandleAudioAssetsLoaded();
		return;
	}
	AudioLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Paths, FStreamableDelegate::CreateUObject(this, &ThisClass::HandleAudioAssetsLoaded));
	if (!AudioLoadHandle.IsValid() || AudioLoadHandle->HasLoadCompleted()) { HandleAudioAssetsLoaded(); }
}

void UTerAudioSettingsSubsystem::HandleAudioAssetsLoaded()
{
	AudioLoadHandle.Reset();
	auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	if (!Settings) { return; }
	Settings->CacheAudioAssets();
	if (bWorldHasBegunPlay) { Settings->ApplyAudioSettings(GetWorld()); }
}

void UTerAudioSettingsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bWorldHasBegunPlay = true;
	if (auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()))
	{
		Settings->ApplyAudioSettings(&InWorld);
		Settings->ApplyAudioOutputDevice(&InWorld);
		// The game viewport may not exist yet when the settings are first applied at startup.
		UTerGameUserSettings::ApplyDisplayGamma(Settings->Brightness);
	}
}

void UTerPIESettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if WITH_EDITOR
	if (GIsEditor && GEngine)
	{
		bCapturedEditorState = true;
		EditorQualityLevels = Scalability::GetQualityLevels();
	}
#endif
}

void UTerPIESettingsSubsystem::Deinitialize()
{
#if WITH_EDITOR
	if (bCapturedEditorState && GEngine)
	{
		// Graphics presets changed during PIE must not stay on the editor viewports or in its config.
		if (Scalability::GetQualityLevels() != EditorQualityLevels)
		{
			Scalability::SetQualityLevels(EditorQualityLevels);
			Scalability::SaveState(GEditorSettingsIni);
		}
	}
	// The editor ends its game localization preview with PIE, so the preview culture only lives for this session.
#endif
	Super::Deinitialize();
}

FString UTerPIESettingsSubsystem::GetGameCulture(const UObject* WorldContextObject)
{
#if WITH_EDITOR
	if (GIsEditor)
	{
		const UGameInstance* GameInstance = WorldContextObject && WorldContextObject->GetWorld() ? WorldContextObject->GetWorld()->GetGameInstance() : nullptr;
		const UTerPIESettingsSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTerPIESettingsSubsystem>() : nullptr;
		if (Subsystem && !Subsystem->PreviewCulture.IsEmpty()) { return Subsystem->PreviewCulture; }
		// PIE starts with the editor's "preview game language" setting, or the native game language.
		const FString Configured = FTextLocalizationManager::Get().GetConfiguredGameLocalizationPreviewLanguage();
		return Configured.IsEmpty() ? FTextLocalizationManager::Get().GetNativeCultureName(ELocalizedTextSourceCategory::Game) : Configured;
	}
#endif
	return FInternationalization::Get().GetCurrentCulture()->GetName();
}

void UTerPIESettingsSubsystem::ApplyGameCulture(const UObject* WorldContextObject, const FString& Culture)
{
#if WITH_EDITOR
	if (GIsEditor)
	{
		// Changing the culture here would switch the editor UI language and save it to the editor config.
		FTextLocalizationManager::Get().EnableGameLocalizationPreview(Culture);
		const UGameInstance* GameInstance = WorldContextObject && WorldContextObject->GetWorld() ? WorldContextObject->GetWorld()->GetGameInstance() : nullptr;
		if (UTerPIESettingsSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTerPIESettingsSubsystem>() : nullptr)
		{
			Subsystem->PreviewCulture = Culture;
		}
		return;
	}
#endif
	UKismetInternationalizationLibrary::SetCurrentCulture(Culture, true);
}
