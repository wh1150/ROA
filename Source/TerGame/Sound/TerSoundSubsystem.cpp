#include "Sound/TerSoundSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

namespace TerSoundSubsystemPrivate
{
	bool CanPlayAudio(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_DedicatedServer;
	}

	float SanitizeVolume(const float Volume)
	{
		return FMath::IsFinite(Volume) ? FMath::Max(0.0f, Volume) : 1.0f;
	}

	float SanitizePitch(const float Pitch)
	{
		return FMath::IsFinite(Pitch) ? FMath::Max(0.01f, Pitch) : 1.0f;
	}

	float SanitizeStartTime(const float StartTime)
	{
		return FMath::IsFinite(StartTime) ? FMath::Max(0.0f, StartTime) : 0.0f;
	}
}

void UTerSoundSubsystem::Deinitialize()
{
	if (IsValid(CurrentBGMComponent))
	{
		CurrentBGMComponent->Stop();
	}
	if (IsValid(CurrentAmbientComponent))
	{
		CurrentAmbientComponent->Stop();
	}

	CurrentBGMComponent = nullptr;
	CurrentAmbientComponent = nullptr;
	Super::Deinitialize();
}

UTerSoundSubsystem* UTerSoundSubsystem::Get(const UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject))
	{
		return nullptr;
	}

	const UWorld* World = WorldContextObject->GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTerSoundSubsystem>() : nullptr;
}

void UTerSoundSubsystem::PlaySFX(USoundBase* Sound, const float Volume, const float Pitch, const float StartTime)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return;
	}

	UGameplayStatics::PlaySound2D(
		World,
		Sound,
		TerSoundSubsystemPrivate::SanitizeVolume(Volume) * SFXVolume * MasterVolume,
		TerSoundSubsystemPrivate::SanitizePitch(Pitch),
		TerSoundSubsystemPrivate::SanitizeStartTime(StartTime));
}

void UTerSoundSubsystem::PlaySFXAtLocation(
	USoundBase* Sound,
	const FVector Location,
	const FRotator Rotation,
	const float Volume,
	const float Pitch,
	const float StartTime,
	USoundAttenuation* AttenuationSettings,
	USoundConcurrency* ConcurrencySettings)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		World,
		Sound,
		Location,
		Rotation,
		TerSoundSubsystemPrivate::SanitizeVolume(Volume) * SFXVolume * MasterVolume,
		TerSoundSubsystemPrivate::SanitizePitch(Pitch),
		TerSoundSubsystemPrivate::SanitizeStartTime(StartTime),
		AttenuationSettings,
		ConcurrencySettings);
}

void UTerSoundSubsystem::PlaySFXAtLocationRandomPitch(
	USoundBase* Sound, const FVector Location, const float PitchMin, const float PitchMax)
{
	const float Min = TerSoundSubsystemPrivate::SanitizePitch(PitchMin);
	const float Max = TerSoundSubsystemPrivate::SanitizePitch(PitchMax);
	const float Pitch = FMath::FRandRange(FMath::Min(Min, Max), FMath::Max(Min, Max));
	PlaySFXAtLocation(Sound, Location, FRotator::ZeroRotator, 1.0f, Pitch);
}

UAudioComponent* UTerSoundSubsystem::SpawnSFXAtLocation(
	USoundBase* Sound, const FVector Location, const float Volume, const float Pitch)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return nullptr;
	}
	return UGameplayStatics::SpawnSoundAtLocation(World, Sound, Location, FRotator::ZeroRotator,
		TerSoundSubsystemPrivate::SanitizeVolume(Volume) * SFXVolume * MasterVolume,
		TerSoundSubsystemPrivate::SanitizePitch(Pitch));
}

void UTerSoundSubsystem::PlayBGM(USoundBase* Sound, const float FadeDuration, const float Volume)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return;
	}

	const float SafeFadeDuration = FMath::IsFinite(FadeDuration) ? FMath::Max(0.0f, FadeDuration) : 1.0f;
	const float SafeVolume = TerSoundSubsystemPrivate::SanitizeVolume(Volume);
	const float TargetVolume = SafeVolume * BGMVolume * MasterVolume;

	if (IsValid(CurrentBGMComponent) && CurrentBGMComponent->IsPlaying()
		&& CurrentBGMComponent->GetSound() == Sound)
	{
		CurrentBGMBaseVolume = SafeVolume;
		CurrentBGMComponent->SetVolumeMultiplier(CurrentBGMBaseVolume * BGMVolume * MasterVolume);
		return;
	}

	UAudioComponent* NewBGMComponent = UGameplayStatics::CreateSound2D(
		World,
		Sound,
		TargetVolume,
		1.0f,
		0.0f,
		nullptr,
		true,
		true);

	if (!IsValid(NewBGMComponent))
	{
		return;
	}

	UAudioComponent* PreviousBGMComponent = CurrentBGMComponent;
	CurrentBGMComponent = NewBGMComponent;
	CurrentBGMBaseVolume = SafeVolume;

	if (IsValid(PreviousBGMComponent) && PreviousBGMComponent->IsPlaying())
	{
		PreviousBGMComponent->FadeOut(SafeFadeDuration, 0.0f);
	}

	CurrentBGMComponent->FadeIn(SafeFadeDuration, BGMDuckMultiplier);
}

void UTerSoundSubsystem::StopBGM(const float FadeOutDuration)
{
	UAudioComponent* BGMComponentToStop = CurrentBGMComponent;
	CurrentBGMComponent = nullptr;

	if (!IsValid(BGMComponentToStop) || !BGMComponentToStop->IsPlaying())
	{
		return;
	}

	const float SafeFadeOutDuration = FMath::IsFinite(FadeOutDuration)
		? FMath::Max(0.0f, FadeOutDuration)
		: 1.0f;
	BGMComponentToStop->FadeOut(SafeFadeOutDuration, 0.0f);
}

void UTerSoundSubsystem::PlayAmbient(
	USoundBase* Sound,
	const float FadeDuration,
	const float Volume)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return;
	}

	const float SafeFadeDuration = FMath::IsFinite(FadeDuration)
		? FMath::Max(0.0f, FadeDuration)
		: 1.0f;
	const float SafeVolume = TerSoundSubsystemPrivate::SanitizeVolume(Volume);
	const float TargetVolume = SafeVolume * BGMVolume * MasterVolume;

	if (IsValid(CurrentAmbientComponent)
		&& CurrentAmbientComponent->IsPlaying()
		&& CurrentAmbientComponent->GetSound() == Sound)
	{
		CurrentAmbientBaseVolume = SafeVolume;
		CurrentAmbientComponent->SetVolumeMultiplier(
			CurrentAmbientBaseVolume * BGMVolume * MasterVolume);
		return;
	}

	UAudioComponent* NewAmbientComponent = UGameplayStatics::CreateSound2D(
		World,
		Sound,
		TargetVolume,
		1.0f,
		0.0f,
		nullptr,
		true,
		true);
	if (!IsValid(NewAmbientComponent))
	{
		return;
	}

	UAudioComponent* PreviousAmbientComponent = CurrentAmbientComponent;
	CurrentAmbientComponent = NewAmbientComponent;
	CurrentAmbientBaseVolume = SafeVolume;

	if (IsValid(PreviousAmbientComponent)
		&& PreviousAmbientComponent->IsPlaying())
	{
		PreviousAmbientComponent->FadeOut(SafeFadeDuration, 0.0f);
	}

	CurrentAmbientComponent->FadeIn(
		SafeFadeDuration,
		1.0f);
}

void UTerSoundSubsystem::SetMasterVolume(const float InVolume)
{
	MasterVolume = FMath::IsFinite(InVolume) ? FMath::Clamp(InVolume, 0.0f, 1.0f) : 1.0f;

	if (IsValid(CurrentBGMComponent))
	{
		CurrentBGMComponent->SetVolumeMultiplier(CurrentBGMBaseVolume * BGMVolume * MasterVolume);
	}
	if (IsValid(CurrentAmbientComponent))
	{
		CurrentAmbientComponent->SetVolumeMultiplier(
			CurrentAmbientBaseVolume * BGMVolume * MasterVolume);
	}
}

void UTerSoundSubsystem::SetSFXVolume(const float InVolume)
{
	SFXVolume = FMath::IsFinite(InVolume) ? FMath::Clamp(InVolume, 0.0f, 1.0f) : 1.0f;
}

void UTerSoundSubsystem::SetBGMVolume(const float InVolume)
{
	BGMVolume = FMath::IsFinite(InVolume) ? FMath::Clamp(InVolume, 0.0f, 1.0f) : 1.0f;

	if (IsValid(CurrentBGMComponent))
	{
		CurrentBGMComponent->SetVolumeMultiplier(CurrentBGMBaseVolume * BGMVolume * MasterVolume);
	}
	if (IsValid(CurrentAmbientComponent))
	{
		CurrentAmbientComponent->SetVolumeMultiplier(
			CurrentAmbientBaseVolume * BGMVolume * MasterVolume);
	}
}

void UTerSoundSubsystem::SetBGMDuckMultiplier(
	const float InMultiplier,
	const float FadeDuration)
{
	BGMDuckMultiplier = FMath::IsFinite(InMultiplier)
		? FMath::Clamp(InMultiplier, 0.0f, 1.0f)
		: 1.0f;
	if (!IsValid(CurrentBGMComponent))
	{
		return;
	}

	const float SafeFadeDuration = FMath::IsFinite(FadeDuration)
		? FMath::Max(0.0f, FadeDuration)
		: 0.25f;
	CurrentBGMComponent->AdjustVolume(SafeFadeDuration, BGMDuckMultiplier);
}
