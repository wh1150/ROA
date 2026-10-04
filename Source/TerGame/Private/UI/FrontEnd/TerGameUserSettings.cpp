#include "UI/FrontEnd/TerGameUserSettings.h"

#include "AudioDevice.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameUserSettings)

namespace
{
	float ValidVolume(float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 1.f; }
}

void UTerGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	MasterVolume = MusicVolume = EffectsVolume = DialogueVolume = 1.f;
}

void UTerGameUserSettings::ValidateSettings()
{
	Super::ValidateSettings();
	SanitizeAudioVolumes();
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
	if (auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings())) { Settings->ApplyAudioSettings(&InWorld); }
}
