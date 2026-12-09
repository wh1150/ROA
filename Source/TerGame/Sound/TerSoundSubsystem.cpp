#include "Sound/TerSoundSubsystem.h"

#include "AudioDevice.h"
#include "AudioParameter.h"
#include "CollisionQueryParams.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/TerMusicRegionSubsystem.h"
#include "Sound/TerFootstepVFXData.h"
#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Sound/TerSoundTags.h"
#include "Sound/TerWetZonePhysicalMaterial.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/Style/TerUIStyleSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerSound, Log, All);

namespace TerSoundSubsystemPrivate
{
	// AdjustVolume treats nearly-zero targets as a stop request.
	constexpr float MinimumDuckFadeLevel = 0.001f;

	// 월드 시간 느려짐(저스트 회피 슬로 등)에 맞춰 피치를 낮추는 소리: 보스·적(Walker 등)은 월드 시간으로 움직이므로 소리도 같이 느려진다.
	bool IsBossSound(FGameplayTag SoundTag)
	{
		static const FGameplayTag BossSoundTag = FGameplayTag::RequestGameplayTag(TEXT("Ter.Sound.Boss"));
		static const FGameplayTag EnemySoundTag = FGameplayTag::RequestGameplayTag(TEXT("Ter.Sound.Enemy"), false);
		return SoundTag.MatchesTag(BossSoundTag) || (EnemySoundTag.IsValid() && SoundTag.MatchesTag(EnemySoundTag));
	}

	float BossSoundPitch(const UWorld* World)
	{
		return World ? FMath::Max(0.01f, World->GetWorldSettings()->GetEffectiveTimeDilation()) : 1.0f;
	}

	// 슬로 시 피치와 함께 고음을 살짝 깎아 먹먹하게: 컷오프 = 20kHz * 배율^0.75 (0.5 → 약 12kHz, 0.2 → 약 6kHz, 0.1 → 약 3.6kHz).
	void ApplyBossSoundLowPass(UAudioComponent& Component, float Dilation)
	{
		constexpr float FullBandFrequency = 20000.0f;
		constexpr float MinFrequency = 2500.0f;
		constexpr float CurveExponent = 0.75f;
		const bool bSlowed = Dilation < 0.99f;
		Component.SetLowPassFilterEnabled(bSlowed);
		if (bSlowed)
		{
			Component.SetLowPassFilterFrequency(FMath::Max(MinFrequency, FullBandFrequency * FMath::Pow(Dilation, CurveExponent)));
		}
	}

	bool CanPlayAudio(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_DedicatedServer;
	}

	float SanitizeVolume(float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 1.0f;
	}

	float SanitizePitch(float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Max(0.01f, Value) : 1.0f;
	}

	/** Traces below the actor (or the given foot's X/Y) on its own collision channel, matching what movement stands on. */
	bool TraceFootstepGround(const UWorld& World, const AActor& Actor, FName FootSocket, FHitResult& OutHit)
	{
		FVector TraceStart = Actor.GetActorLocation();
		const ACharacter* Character = Cast<ACharacter>(&Actor);
		const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
		if (!FootSocket.IsNone() && Mesh && Mesh->DoesSocketExist(FootSocket))
		{
			const FVector Foot = Mesh->GetSocketLocation(FootSocket);
			TraceStart.X = Foot.X;
			TraceStart.Y = Foot.Y;
		}
		const FVector TraceEnd = TraceStart - FVector::UpVector * (Actor.GetSimpleCollisionHalfHeight() + 50.0f);
		const UPrimitiveComponent* RootPrimitive = Cast<UPrimitiveComponent>(Actor.GetRootComponent());
		const ECollisionChannel Channel = RootPrimitive ? RootPrimitive->GetCollisionObjectType() : ECC_Pawn;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerFootstepSurface), true, &Actor);
		QueryParams.bReturnPhysicalMaterial = true;
		return World.LineTraceSingleByChannel(OutHit, TraceStart, TraceEnd, Channel, QueryParams);
	}

	float SanitizeDuration(float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 0.0f;
	}

	UTerGameUserSettings* GetSettings()
	{
		return Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	}

	void StopPersistentSound(TObjectPtr<UAudioComponent>& Current, TObjectPtr<UAudioComponent>& Fading, float Duration)
	{
		if (IsValid(Fading)) Fading->Stop();
		Fading = Current;
		Current = nullptr;
		if (IsValid(Fading))
		{
			const float SafeDuration = SanitizeDuration(Duration);
			if (SafeDuration > 0.0f) Fading->FadeOut(SafeDuration, 0.0f);
			else Fading->Stop();
		}
	}

	bool PlayPersistentSound(UWorld* World, USoundBase* Sound, bool bIsMusic, float Duration, float Volume, float FadeLevel,
		TObjectPtr<UAudioComponent>& Current, TObjectPtr<UAudioComponent>& Fading,
		TOptional<float> FadeOutDuration = {}, bool bPersistAcrossTravel = true)
	{
		if (!IsValid(Sound) || !CanPlayAudio(World))
		{
			return false;
		}

		const float SafeVolume = SanitizeVolume(Volume);
		if (IsValid(Current) && Current->IsPlaying() && Current->GetSound() == Sound)
		{
			Current->SetVolumeMultiplier(SafeVolume);
			return true;
		}

		// Create first: a failed creation must not discard the current music.
		UAudioComponent* NewComponent = UGameplayStatics::CreateSound2D(
			World, Sound, SafeVolume, 1.0f, 0.0f, nullptr, bPersistAcrossTravel, true);
		if (!IsValid(NewComponent))
		{
			return false;
		}

		// Keep BGM audible in paused menus while routing it through the music mix.
		NewComponent->bIsUISound = bIsMusic;
		if (bIsMusic)
		{
			if (const UTerGameUserSettings* Settings = GetSettings())
			{
				NewComponent->SoundClassOverride = Settings->MusicSoundClass.Get();
			}
		}

		StopPersistentSound(Current, Fading, FadeOutDuration.Get(Duration));
		Current = NewComponent;
		Current->FadeIn(SanitizeDuration(Duration), FadeLevel);
		return true;
	}
}

void UTerSoundSubsystem::Deinitialize()
{
	for (const TWeakObjectPtr<UAudioComponent>& Entry : BossSoundComponents)
	{
		if (UAudioComponent* Component = Entry.Get())
		{
			Component->SetPitchMultiplier(1.0f);
			Component->SetLowPassFilterEnabled(false);
		}
	}
	BossSoundComponents.Reset();
	TerSoundSubsystemPrivate::StopPersistentSound(CurrentBGMComponent, FadingBGMComponent, 0.0f);
	TerSoundSubsystemPrivate::StopPersistentSound(CurrentAmbientComponent, FadingAmbientComponent, 0.0f);
	FadingBGMComponent = nullptr;
	FadingAmbientComponent = nullptr;
	CurrentMusicTag = FGameplayTag();
	SoundsByTag.Empty();
	RegisteredCatalogs.Empty();
	ReportedMissingTags.Empty();
	Super::Deinitialize();
}

UTerSoundSubsystem* UTerSoundSubsystem::Get(const UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject)) return nullptr;
	const UWorld* World = WorldContextObject->GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTerSoundSubsystem>() : nullptr;
}

bool UTerSoundSubsystem::RegisterCatalog(UTerSoundCatalog* Catalog)
{
	if (!IsValid(Catalog) || Catalog->Sounds.IsEmpty())
	{
		UE_LOG(LogTerSound, Error, TEXT("Cannot register sound catalog: null or empty catalog."));
		return false;
	}
	for (FTerSoundCatalogRegistration& Registration : RegisteredCatalogs)
	{
		if (Registration.Catalog == Catalog)
		{
			++Registration.ReferenceCount;
			return true;
		}
	}

	// Validate the whole scope before publishing any entry. Playback never loads assets.
	for (const auto& Pair : Catalog->Sounds)
	{
		if (!Pair.Key.IsValid() || !IsValid(Pair.Value.Get()))
		{
			UE_LOG(LogTerSound, Error, TEXT("Cannot register sound catalog %s: invalid tag or sound not preloaded (%s)."),
				*GetNameSafe(Catalog), *Pair.Key.ToString());
			return false;
		}
		if (SoundsByTag.Contains(Pair.Key))
		{
			UE_LOG(LogTerSound, Error, TEXT("Cannot register sound catalog %s: duplicate tag %s."),
				*GetNameSafe(Catalog), *Pair.Key.ToString());
			return false;
		}
	}

	FTerSoundCatalogRegistration& Registration = RegisteredCatalogs.AddDefaulted_GetRef();
	Registration.Catalog = Catalog;
	Registration.Tags.Reserve(Catalog->Sounds.Num());
	for (const auto& Pair : Catalog->Sounds)
	{
		SoundsByTag.Add(Pair.Key, Pair.Value.Get());
		Registration.Tags.Add(Pair.Key);
		ReportedMissingTags.Remove(Pair.Key);
	}
	if (UWorld* World = GetWorld())
	{
		if (UTerMusicRegionSubsystem* Regions = World->GetSubsystem<UTerMusicRegionSubsystem>())
		{
			Regions->NotifyCatalogChanged();
		}
	}
	return true;
}

void UTerSoundSubsystem::UnregisterCatalog(UTerSoundCatalog* Catalog)
{
	const int32 Index = RegisteredCatalogs.IndexOfByPredicate(
		[Catalog](const FTerSoundCatalogRegistration& Registration) { return Registration.Catalog == Catalog; });
	if (Index == INDEX_NONE) return;
	FTerSoundCatalogRegistration& Registration = RegisteredCatalogs[Index];
	if (--Registration.ReferenceCount > 0) return;

	for (const FGameplayTag Tag : Registration.Tags) SoundsByTag.Remove(Tag);
	RegisteredCatalogs.RemoveAtSwap(Index);
	if (UWorld* World = GetWorld())
	{
		if (UTerMusicRegionSubsystem* Regions = World->GetSubsystem<UTerMusicRegionSubsystem>())
		{
			Regions->NotifyCatalogChanged();
		}
	}
	if (CurrentMusicTag.IsValid() && !IsSoundRegistered(CurrentMusicTag)) StopMusic(0.0f);
}

bool UTerSoundSubsystem::IsSoundRegistered(FGameplayTag SoundTag) const
{
	const TObjectPtr<USoundBase>* Sound = SoundsByTag.Find(SoundTag);
	return Sound && IsValid(Sound->Get());
}

float UTerSoundSubsystem::GetSoundDuration(FGameplayTag SoundTag) const
{
	const TObjectPtr<USoundBase>* Sound = SoundsByTag.Find(SoundTag);
	return Sound && IsValid(Sound->Get()) ? Sound->Get()->GetDuration() : 0.f;
}

USoundBase* UTerSoundSubsystem::FindSound(FGameplayTag SoundTag)
{
	if (const TObjectPtr<USoundBase>* Sound = SoundsByTag.Find(SoundTag); Sound && IsValid(Sound->Get()))
	{
		return Sound->Get();
	}
	if (!ReportedMissingTags.Contains(SoundTag))
	{
		ReportedMissingTags.Add(SoundTag);
		UE_LOG(LogTerSound, Warning, TEXT("Sound tag %s is not registered. Preload its catalog before playback."), *SoundTag.ToString());
	}
	return nullptr;
}

void UTerSoundSubsystem::Play2D(FGameplayTag SoundTag)
{
	if (!TerSoundSubsystemPrivate::CanPlayAudio(GetWorld())) return;
	if (USoundBase* Sound = FindSound(SoundTag))
	{
		if (TerSoundSubsystemPrivate::IsBossSound(SoundTag))
		{
			UAudioComponent* Component = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.0f,
				TerSoundSubsystemPrivate::BossSoundPitch(GetWorld()));
			if (Component)
			{
				Component->bIsUISound = false;
				Component->Play();
				TrackBossSound(SoundTag, Component);
			}
			return;
		}
		UGameplayStatics::PlaySound2D(GetWorld(), Sound, 1.0f, 1.0f, 0.0f, nullptr, nullptr, false);
	}
}

void UTerSoundSubsystem::PlayUI(FGameplayTag SoundTag)
{
	if (TerSoundSubsystemPrivate::CanPlayAudio(GetWorld()))
	{
		PlayUISound(FindSound(SoundTag));
	}
}

void UTerSoundSubsystem::PlayUISound(USoundBase* Sound)
{
	UWorld* World = GetWorld();
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(World))
	{
		return;
	}

	if (UAudioComponent* Audio = UGameplayStatics::CreateSound2D(World, Sound))
	{
		Audio->SoundClassOverride = UTerUIStyleSettings::Get().UISoundClass.Get();
		Audio->Play();
	}
}

void UTerSoundSubsystem::PlayAtLocation(FGameplayTag SoundTag, FVector Location, AActor* SourceActor)
{
	UWorld* World = GetWorld();
	if (!TerSoundSubsystemPrivate::CanPlayAudio(World) || Location.ContainsNaN()) return;
	if (SourceActor && (!IsValid(SourceActor) || SourceActor->GetWorld() != World)) return;
	if (USoundBase* Sound = FindSound(SoundTag))
	{
		if (TerSoundSubsystemPrivate::IsBossSound(SoundTag))
		{
			UAudioComponent* Component = UGameplayStatics::SpawnSoundAtLocation(
				SourceActor ? static_cast<UObject*>(SourceActor) : static_cast<UObject*>(World),
				Sound, Location, FRotator::ZeroRotator, 1.0f, TerSoundSubsystemPrivate::BossSoundPitch(World));
			TrackBossSound(SoundTag, Component);
			return;
		}
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FRotator::ZeroRotator,
			1.0f, 1.0f, 0.0f, nullptr, nullptr, SourceActor);
	}
}

UAudioComponent* UTerSoundSubsystem::SpawnAtLocation(FGameplayTag SoundTag, FVector Location)
{
	UWorld* World = GetWorld();
	if (!TerSoundSubsystemPrivate::CanPlayAudio(World) || Location.ContainsNaN()) return nullptr;
	USoundBase* Sound = FindSound(SoundTag);
	const float Pitch = TerSoundSubsystemPrivate::IsBossSound(SoundTag) ? TerSoundSubsystemPrivate::BossSoundPitch(World) : 1.0f;
	UAudioComponent* Component = Sound ? UGameplayStatics::SpawnSoundAtLocation(World, Sound, Location,
		FRotator::ZeroRotator, 1.0f, Pitch) : nullptr;
	TrackBossSound(SoundTag, Component);
	return Component;
}

UAudioComponent* UTerSoundSubsystem::SpawnAttached(FGameplayTag SoundTag, USceneComponent* Component, FName SocketName)
{
	if (!TerSoundSubsystemPrivate::CanPlayAudio(GetWorld()) || !IsValid(Component) || Component->GetWorld() != GetWorld()) return nullptr;
	USoundBase* Sound = FindSound(SoundTag);
	const float Pitch = TerSoundSubsystemPrivate::IsBossSound(SoundTag) ? TerSoundSubsystemPrivate::BossSoundPitch(GetWorld()) : 1.0f;
	UAudioComponent* Audio = SpawnAttachedWithParameters(Sound, Component, SocketName, 1.0f, Pitch, {});
	TrackBossSound(SoundTag, Audio);
	return Audio;
}

UAudioComponent* UTerSoundSubsystem::SpawnAttachedFadeIn(FGameplayTag SoundTag, USceneComponent* Component, float FadeInTime, FName SocketName)
{
	if (!TerSoundSubsystemPrivate::CanPlayAudio(GetWorld()) || !IsValid(Component) || Component->GetWorld() != GetWorld()) return nullptr;
	USoundBase* Sound = FindSound(SoundTag);
	const float Pitch = TerSoundSubsystemPrivate::IsBossSound(SoundTag) ? TerSoundSubsystemPrivate::BossSoundPitch(GetWorld()) : 1.0f;
	UAudioComponent* Audio = SpawnAttachedWithParameters(Sound, Component, SocketName, 1.0f, Pitch, {}, FadeInTime);
	TrackBossSound(SoundTag, Audio);
	return Audio;
}

UAudioComponent* UTerSoundSubsystem::SpawnAttachedWithParameters(USoundBase* Sound, USceneComponent* Component,
	FName SocketName, float VolumeMultiplier, float PitchMultiplier, TArray<FAudioParameter>&& Parameters, float FadeInTime)
{
	// Mirrors UGameplayStatics::SpawnSoundAttached (SnapToTarget, stop with owner, auto destroy), which cannot set parameters before Play.
	UWorld* World = GetWorld();
	if (!Sound || !TerSoundSubsystemPrivate::CanPlayAudio(World) || !IsValid(Component) || Component->GetWorld() != World) return nullptr;

	FAudioDevice::FCreateComponentParams Params(World, Component->GetOwner());
	Params.SetLocation(Component->GetSocketLocation(SocketName));
	Params.bStopWhenOwnerDestroyed = true;
	UAudioComponent* Audio = FAudioDevice::CreateComponent(Sound, Params);
	if (!Audio) return nullptr;

	Audio->AttachToComponent(Component, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	Audio->SetVolumeMultiplier(VolumeMultiplier);
	Audio->SetPitchMultiplier(PitchMultiplier);
	Audio->bAllowSpatialization = Params.ShouldUseAttenuation();
	Audio->bIsUISound = !World->IsGameWorld();
	Audio->bAutoDestroy = true;
	Audio->SubtitlePriority = Sound->GetSubtitlePriority();
	if (!Parameters.IsEmpty()) Audio->SetParameters(MoveTemp(Parameters));
	if (FadeInTime > 0.f) Audio->FadeIn(FadeInTime);
	else Audio->Play();
	return Audio;
}

bool UTerSoundSubsystem::TryPlayFoleyEvent(AActor* SourceActor, FGameplayTag FoleyEvent,
	UAudioComponent*& AudioComponent, float VolumeMultiplier, float PitchMultiplier, FName FootSocket)
{
	AudioComponent = nullptr;
	if (!IsValid(SourceActor) || SourceActor->GetWorld() != GetWorld()) return false;

	const UTerSoundCatalogComponent* Scope = SourceActor->FindComponentByClass<UTerSoundCatalogComponent>();
	if (!Scope) return false;
	const FGameplayTag* SoundTag = Scope->Catalog ? Scope->Catalog->FoleyEventTags.Find(FoleyEvent) : nullptr;
	const bool bHasSound = SoundTag && SoundTag->IsValid();

	UWorld* World = GetWorld();
	if (!TerSoundSubsystemPrivate::CanPlayAudio(World)) return bHasSound;

	const bool bNeedsSurfaceParameter = bHasSound
		&& (SoundTag->MatchesTag(TerSoundTags::Player_Footstep) || SoundTag->MatchesTag(TerSoundTags::Player_Land));
	if (!bHasSound && !Scope->FootstepVFX) return false;

	// One ground trace serves both the sound's SurfaceType parameter and the footstep VFX.
	FHitResult GroundHit;
	const bool bHitGround = (bNeedsSurfaceParameter || Scope->FootstepVFX)
		&& TerSoundSubsystemPrivate::TraceFootstepGround(*World, *SourceActor, FootSocket, GroundHit);
	EPhysicalSurface SurfaceType = bHitGround
		? UPhysicalMaterial::DetermineSurfaceType(GroundHit.PhysMaterial.Get())
		: SurfaceType_Default;
	if (const UTerWetZonePhysicalMaterial* WetZone = bHitGround ? Cast<UTerWetZonePhysicalMaterial>(GroundHit.PhysMaterial.Get()) : nullptr)
	{
		SurfaceType = WetZone->ResolveSurface(*World, GroundHit);
	}

	if (bHitGround && Scope->FootstepVFX)
	{
		if (UNiagaraSystem* Effect = Scope->FootstepVFX->FindEffect(FoleyEvent, SurfaceType))
		{
			const FRotator Rotation = FRotationMatrix::MakeFromZX(GroundHit.ImpactNormal, SourceActor->GetActorForwardVector()).Rotator();
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Effect, GroundHit.ImpactPoint, Rotation,
				FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
	}

	if (!bHasSound) return false;

	TArray<FAudioParameter> Parameters;
	if (bNeedsSurfaceParameter)
	{
		static const FName SurfaceTypeParameter(TEXT("SurfaceType"));
		Parameters.Emplace(SurfaceTypeParameter, static_cast<int32>(SurfaceType));
	}

	AudioComponent = SpawnAttachedWithParameters(FindSound(*SoundTag), SourceActor->GetRootComponent(), NAME_None,
		TerSoundSubsystemPrivate::SanitizeVolume(VolumeMultiplier),
		TerSoundSubsystemPrivate::SanitizePitch(PitchMultiplier), MoveTemp(Parameters));
	TrackBossSound(*SoundTag, AudioComponent);
	return true;
}

void UTerSoundSubsystem::TrackBossSound(FGameplayTag SoundTag, UAudioComponent* Component)
{
	if (!Component || !TerSoundSubsystemPrivate::IsBossSound(SoundTag)) { return; }
	BossSoundComponents.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& Entry)
	{
		return !Entry.IsValid() || !Entry->IsPlaying();
	});
	BossSoundComponents.Add(Component);
	TerSoundSubsystemPrivate::ApplyBossSoundLowPass(*Component, TerSoundSubsystemPrivate::BossSoundPitch(Component->GetWorld()));
}

void UTerSoundSubsystem::UpdateBossSoundTimeDilation(UWorld* World)
{
	const float Pitch = TerSoundSubsystemPrivate::BossSoundPitch(World);
	for (int32 Index = BossSoundComponents.Num() - 1; Index >= 0; --Index)
	{
		UAudioComponent* Component = BossSoundComponents[Index].Get();
		if (!Component || !Component->IsPlaying())
		{
			BossSoundComponents.RemoveAtSwap(Index);
		}
		else if (Component->GetWorld() == World && !FMath::IsNearlyEqual(Component->PitchMultiplier, Pitch))
		{
			Component->SetPitchMultiplier(Pitch);
			TerSoundSubsystemPrivate::ApplyBossSoundLowPass(*Component, Pitch);
		}
	}
}

void UTerSoundSubsystem::PlayMusic(FGameplayTag SoundTag, float FadeDuration)
{
	if (!TerSoundSubsystemPrivate::CanPlayAudio(GetWorld()))
	{
		return;
	}

	USoundBase* Sound = FindSound(SoundTag);
	if (TerSoundSubsystemPrivate::PlayPersistentSound(GetWorld(), Sound, /*bIsMusic=*/true, FadeDuration, 1.0f,
		FMath::Max(BGMDuckMultiplier, TerSoundSubsystemPrivate::MinimumDuckFadeLevel), CurrentBGMComponent, FadingBGMComponent))
	{
		CurrentMusicTag = SoundTag;
	}
}

void UTerSoundSubsystem::StopMusic(float FadeDuration)
{
	CurrentMusicTag = FGameplayTag();
	TerSoundSubsystemPrivate::StopPersistentSound(CurrentBGMComponent, FadingBGMComponent, FadeDuration);
}

bool UTerSoundSubsystem::PlayWorldMusic(UWorld* World, USoundBase* Music, float FadeIn, float FadeOut)
{
	if (!TerSoundSubsystemPrivate::PlayPersistentSound(World, Music, /*bIsMusic=*/true, FadeIn, 1.0f,
		FMath::Max(BGMDuckMultiplier, TerSoundSubsystemPrivate::MinimumDuckFadeLevel),
		CurrentBGMComponent, FadingBGMComponent, FadeOut, false))
	{
		return false;
	}
	CurrentMusicTag = FGameplayTag();
	return true;
}

void UTerSoundSubsystem::PlaySFX(USoundBase* Sound, float Volume, float Pitch, float StartTime)
{
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(GetWorld())) return;
	UGameplayStatics::PlaySound2D(GetWorld(), Sound, TerSoundSubsystemPrivate::SanitizeVolume(Volume),
		TerSoundSubsystemPrivate::SanitizePitch(Pitch), TerSoundSubsystemPrivate::SanitizeDuration(StartTime));
}

void UTerSoundSubsystem::PlaySFXAtLocation(USoundBase* Sound, FVector Location, FRotator Rotation, float Volume,
	float Pitch, float StartTime, USoundAttenuation* AttenuationSettings, USoundConcurrency* ConcurrencySettings)
{
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(GetWorld())) return;
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, Location, Rotation,
		TerSoundSubsystemPrivate::SanitizeVolume(Volume), TerSoundSubsystemPrivate::SanitizePitch(Pitch),
		TerSoundSubsystemPrivate::SanitizeDuration(StartTime), AttenuationSettings, ConcurrencySettings);
}

void UTerSoundSubsystem::PlaySFXAtLocationRandomPitch(USoundBase* Sound, FVector Location, float PitchMin, float PitchMax)
{
	const float Min = TerSoundSubsystemPrivate::SanitizePitch(PitchMin);
	const float Max = TerSoundSubsystemPrivate::SanitizePitch(PitchMax);
	PlaySFXAtLocation(Sound, Location, FRotator::ZeroRotator, 1.0f, FMath::FRandRange(FMath::Min(Min, Max), FMath::Max(Min, Max)));
}

UAudioComponent* UTerSoundSubsystem::SpawnSFXAtLocation(USoundBase* Sound, FVector Location, float Volume, float Pitch)
{
	if (!IsValid(Sound) || !TerSoundSubsystemPrivate::CanPlayAudio(GetWorld())) return nullptr;
	return UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Sound, Location, FRotator::ZeroRotator,
		TerSoundSubsystemPrivate::SanitizeVolume(Volume), TerSoundSubsystemPrivate::SanitizePitch(Pitch));
}

void UTerSoundSubsystem::PlayBGM(USoundBase* Sound, float FadeDuration, float Volume)
{
	if (TerSoundSubsystemPrivate::PlayPersistentSound(GetWorld(), Sound, /*bIsMusic=*/true, FadeDuration, Volume,
		FMath::Max(BGMDuckMultiplier, TerSoundSubsystemPrivate::MinimumDuckFadeLevel), CurrentBGMComponent, FadingBGMComponent))
	{
		CurrentMusicTag = FGameplayTag();
	}
}

void UTerSoundSubsystem::StopBGM(float FadeOutDuration)
{
	StopMusic(FadeOutDuration);
}

void UTerSoundSubsystem::PlayAmbient(USoundBase* Sound, float FadeDuration, float Volume)
{
	TerSoundSubsystemPrivate::PlayPersistentSound(GetWorld(), Sound, /*bIsMusic=*/false, FadeDuration, Volume, 1.0f,
		CurrentAmbientComponent, FadingAmbientComponent);
}

float UTerSoundSubsystem::GetMasterVolume() const
{
	const UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings();
	return Settings ? Settings->MasterVolume : 1.0f;
}

float UTerSoundSubsystem::GetSFXVolume() const
{
	const UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings();
	return Settings ? Settings->EffectsVolume : 1.0f;
}

float UTerSoundSubsystem::GetBGMVolume() const
{
	const UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings();
	return Settings ? Settings->MusicVolume : 1.0f;
}

void UTerSoundSubsystem::SetMasterVolume(float InVolume)
{
	if (UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings())
	{
		Settings->MasterVolume = InVolume;
		Settings->SanitizeAudioVolumes();
		Settings->ApplyAudioSettings(GetWorld());
	}
}

void UTerSoundSubsystem::SetSFXVolume(float InVolume)
{
	if (UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings())
	{
		Settings->EffectsVolume = InVolume;
		Settings->SanitizeAudioVolumes();
		Settings->ApplyAudioSettings(GetWorld());
	}
}

void UTerSoundSubsystem::SetBGMVolume(float InVolume)
{
	if (UTerGameUserSettings* Settings = TerSoundSubsystemPrivate::GetSettings())
	{
		Settings->MusicVolume = InVolume;
		Settings->SanitizeAudioVolumes();
		Settings->ApplyAudioSettings(GetWorld());
	}
}

void UTerSoundSubsystem::SetBGMDuckMultiplier(float InMultiplier, float FadeDuration)
{
	BGMDuckMultiplier = FMath::IsFinite(InMultiplier) ? FMath::Clamp(InMultiplier, 0.0f, 1.0f) : 1.0f;
	if (IsValid(CurrentBGMComponent))
	{
		// A zero component fader stops playback; preserve the timeline while ducked.
		CurrentBGMComponent->AdjustVolume(TerSoundSubsystemPrivate::SanitizeDuration(FadeDuration),
			FMath::Max(BGMDuckMultiplier, TerSoundSubsystemPrivate::MinimumDuckFadeLevel));
	}
}
