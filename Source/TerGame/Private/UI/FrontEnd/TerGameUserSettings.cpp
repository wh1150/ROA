#include "UI/FrontEnd/TerGameUserSettings.h"

#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Widgets/SWindow.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "InputCoreTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameUserSettings)

namespace
{
	const FKey KeyboardChordPlaceholder(TEXT("TerKeyboardChordPlaceholder"));
	const FKey GamepadChordPlaceholder(TEXT("TerGamepadChordPlaceholder"));

	float ValidVolume(float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 1.f; }
	float ValidRange(float Value, float Minimum, float Maximum, float Fallback)
	{ return FMath::IsFinite(Value) ? FMath::Clamp(Value, Minimum, Maximum) : Fallback; }

	void RegisterChordPlaceholderKeys()
	{
		if (!EKeys::GetKeyDetails(KeyboardChordPlaceholder).IsValid())
		{
			EKeys::AddKey(FKeyDetails(KeyboardChordPlaceholder, NSLOCTEXT("TerInput", "KeyboardChordPlaceholder", "Keyboard Chord"),
				FKeyDetails::NotBlueprintBindableKey));
		}
		if (!EKeys::GetKeyDetails(GamepadChordPlaceholder).IsValid())
		{
			EKeys::AddKey(FKeyDetails(GamepadChordPlaceholder, NSLOCTEXT("TerInput", "GamepadChordPlaceholder", "Gamepad Chord"),
				FKeyDetails::GamepadKey | FKeyDetails::NotBlueprintBindableKey));
		}
	}
}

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
	GamepadDeadZone = 0.15f;
	bInvertLookX = bInvertLookY = false;
	bVibrationEnabled = true;
	InputChordBindings.Reset();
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
	if (GEngine) { GEngine->DisplayGamma = Brightness; }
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
	InputChordBindings.RemoveAll([](const FTerInputChordBinding& Binding)
	{
		return Binding.MappingName.IsNone() || Binding.MappingSlot < 0 || !Binding.BaseKey.IsValid() || Binding.Modifiers.IsEmpty();
	});
	for (FTerInputChordBinding& Binding : InputChordBindings)
	{
		Binding.Modifiers.RemoveAll([&Binding](const FKey& Key)
		{
			return !Key.IsValid() || Key == Binding.BaseKey || Key.IsGamepadKey() != Binding.bGamepad;
		});
	}
	InputChordBindings.RemoveAll([](const FTerInputChordBinding& Binding) { return Binding.Modifiers.IsEmpty(); });
}

const FTerInputChordBinding* UTerGameUserSettings::FindInputChordBinding(
	const FName MappingName, const int32 MappingSlot, const bool bGamepad) const
{
	return InputChordBindings.FindByPredicate([=](const FTerInputChordBinding& Binding)
	{
		return Binding.MappingName == MappingName && Binding.MappingSlot == MappingSlot && Binding.bGamepad == bGamepad;
	});
}

void UTerGameUserSettings::SetInputChordBinding(
	const FName MappingName, const int32 MappingSlot, const bool bGamepad, const FKey BaseKey, const TArray<FKey>& Modifiers)
{
	RemoveInputChordBinding(MappingName, MappingSlot, bGamepad);
	if (!BaseKey.IsValid() || Modifiers.IsEmpty()) { return; }
	FTerInputChordBinding& Binding = InputChordBindings.AddDefaulted_GetRef();
	Binding.MappingName = MappingName;
	Binding.MappingSlot = MappingSlot;
	Binding.bGamepad = bGamepad;
	Binding.BaseKey = BaseKey;
	Binding.Modifiers = Modifiers;
	Binding.Modifiers.Remove(BaseKey);
}

void UTerGameUserSettings::RemoveInputChordBinding(const FName MappingName, const int32 MappingSlot, const bool bGamepad)
{
	InputChordBindings.RemoveAll([=](const FTerInputChordBinding& Binding)
	{
		return Binding.MappingName == MappingName && Binding.MappingSlot == MappingSlot && Binding.bGamepad == bGamepad;
	});
}

void UTerGameUserSettings::ClearInputChordBindings()
{
	InputChordBindings.Reset();
}

FKey UTerGameUserSettings::GetChordPlaceholderKey(const bool bGamepad)
{
	RegisterChordPlaceholderKeys();
	return bGamepad ? GamepadChordPlaceholder : KeyboardChordPlaceholder;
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

void UTerGameUserSettings::ApplyAudioSettings(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) { return; }
	if (auto Device = World->GetAudioDevice()) { Device->SetTransientPrimaryVolume(ValidVolume(MasterVolume)); }
	USoundMix* Mix = UserSoundMix.LoadSynchronous();
	if (!Mix) { return; }
	UGameplayStatics::SetBaseSoundMix(World, Mix);
	const auto Apply = [&](TSoftObjectPtr<USoundClass>& Class, float Volume)
	{
		if (USoundClass* SoundClass = Class.LoadSynchronous())
		{ UGameplayStatics::SetSoundMixClassOverride(World, Mix, SoundClass, ValidVolume(Volume), 1.f, 0.f, true); }
	};
	Apply(MusicSoundClass, MusicVolume); Apply(EffectsSoundClass, EffectsVolume); Apply(DialogueSoundClass, DialogueVolume);
}

bool UTerAudioSettingsSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{ return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

void UTerAudioSettingsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()))
	{
		Settings->ApplyAudioSettings(&InWorld);
		Settings->ApplyAudioOutputDevice(&InWorld);
	}
}
