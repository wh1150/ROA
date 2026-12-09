#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TerSoundSubsystem.generated.h"

class AActor;
class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UTerSoundCatalog;
class UTerMusicRegionSubsystem;
struct FAudioParameter;

/** Snapshot the tags a scope owns so later catalog edits cannot affect release. */
USTRUCT()
struct FTerSoundCatalogRegistration
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UTerSoundCatalog> Catalog;

	UPROPERTY(Transient)
	TArray<FGameplayTag> Tags;

	int32 ReferenceCount = 1;
};

/** Local tag playback. Assets own attenuation, concurrency and mixing. Does not replicate. */
UCLASS(BlueprintType)
class TERGAME_API UTerSoundSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category="Sound|Subsystem", meta=(WorldContext="WorldContextObject"))
	static UTerSoundSubsystem* Get(const UObject* WorldContextObject);

	/** Publish only preloaded catalogs, atomically. Balance every successful registration with release. */
	UFUNCTION(BlueprintCallable, Category="Sound|Catalog")
	bool RegisterCatalog(UTerSoundCatalog* Catalog);

	UFUNCTION(BlueprintCallable, Category="Sound|Catalog")
	void UnregisterCatalog(UTerSoundCatalog* Catalog);

	UFUNCTION(BlueprintPure, Category="Sound|Catalog")
	bool IsSoundRegistered(FGameplayTag SoundTag) const;

	/** Length in seconds of the sound registered for the tag; 0 when unregistered (looping sounds report a very large value). */
	float GetSoundDuration(FGameplayTag SoundTag) const;

	/** Non-spatial gameplay audio; pauses with gameplay. */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback", meta=(GameplayTagFilter="Ter.Sound"))
	void Play2D(FGameplayTag SoundTag);

	/** Non-spatial UI audio, including paused menus. */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback", meta=(GameplayTagFilter="Ter.Sound"))
	void PlayUI(FGameplayTag SoundTag);
	/** Same UI routing for legacy widgets with a direct sound reference. */
	void PlayUISound(USoundBase* Sound);

	/** Boss-tagged one-shots follow world slow motion. SourceActor is the engine concurrency owner. */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback", meta=(GameplayTagFilter="Ter.Sound"))
	void PlayAtLocation(FGameplayTag SoundTag, FVector Location, AActor* SourceActor = nullptr);

	/** Fixed world position, with a returned component for pitch control or early stop. */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback", meta=(GameplayTagFilter="Ter.Sound"))
	UAudioComponent* SpawnAtLocation(FGameplayTag SoundTag, FVector Location);

	/** Auto-destroying instance; retain a weak reference for stop/parameter control. */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback", meta=(GameplayTagFilter="Ter.Sound"))
	UAudioComponent* SpawnAttached(FGameplayTag SoundTag, USceneComponent* Component, FName SocketName = NAME_None);
	/** SpawnAttached that starts silent and fades up to full volume over FadeInTime seconds. */
	UAudioComponent* SpawnAttachedFadeIn(FGameplayTag SoundTag, USceneComponent* Component, float FadeInTime, FName SocketName = NAME_None);

	/** True consumes an event mapped by the source actor's catalog; false leaves it to the original Foley bank.
	 *  Footstep VFX plays independently of the return value. FootSocket picks the foot to trace under (None: actor center). */
	UFUNCTION(BlueprintCallable, Category="Sound|Playback")
	bool TryPlayFoleyEvent(AActor* SourceActor, FGameplayTag FoleyEvent, UAudioComponent*& AudioComponent,
		float VolumeMultiplier = 1.0f, float PitchMultiplier = 1.0f, FName FootSocket = NAME_None);

	/** Same asset does not restart; missing tags/failed creation keep current music. Persists across travel. */
	UFUNCTION(BlueprintCallable, Category="Sound|Music", meta=(GameplayTagFilter="Ter.Sound"))
	void PlayMusic(FGameplayTag SoundTag, float FadeDuration = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Sound|Music")
	void StopMusic(float FadeDuration = 1.0f);

	// Serialized Blueprint/animation compatibility only. New callers use tags.
	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use Play2D or PlayUI with a sound tag."))
	void PlaySFX(USoundBase* Sound, float Volume = 1.0f, float Pitch = 1.0f, float StartTime = 0.0f);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use PlayAtLocation with a sound tag."))
	void PlaySFXAtLocation(USoundBase* Sound, FVector Location, FRotator Rotation = FRotator::ZeroRotator,
		float Volume = 1.0f, float Pitch = 1.0f, float StartTime = 0.0f,
		USoundAttenuation* AttenuationSettings = nullptr, USoundConcurrency* ConcurrencySettings = nullptr);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Author variation in the sound asset and use PlayAtLocation."))
	void PlaySFXAtLocationRandomPitch(USoundBase* Sound, FVector Location, float PitchMin = 0.95f, float PitchMax = 1.05f);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use SpawnAttached with a sound tag."))
	UAudioComponent* SpawnSFXAtLocation(USoundBase* Sound, FVector Location, float Volume = 1.0f, float Pitch = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use PlayMusic with a sound tag."))
	void PlayBGM(USoundBase* Sound, float FadeDuration = 1.0f, float Volume = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use StopMusic."))
	void StopBGM(float FadeOutDuration = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Sound|Legacy", meta=(DeprecatedFunction, DeprecationMessage="Use a tagged attached sound for ambience."))
	void PlayAmbient(USoundBase* Sound, float FadeDuration = 1.0f, float Volume = 1.0f);

	// Existing nodes delegate to user settings; there is no second set of saved volume multipliers.
	UFUNCTION(BlueprintPure, Category="Sound|Volume")
	float GetMasterVolume() const;
	UFUNCTION(BlueprintCallable, Category="Sound|Volume")
	void SetMasterVolume(float InVolume);
	UFUNCTION(BlueprintPure, Category="Sound|Volume")
	float GetSFXVolume() const;
	UFUNCTION(BlueprintCallable, Category="Sound|Volume")
	void SetSFXVolume(float InVolume);
	UFUNCTION(BlueprintPure, Category="Sound|Volume")
	float GetBGMVolume() const;
	UFUNCTION(BlueprintCallable, Category="Sound|Volume")
	void SetBGMVolume(float InVolume);

	/** Temporary music effect, independent of the saved user volume. */
	UFUNCTION(BlueprintCallable, Category="Sound|Music")
	void SetBGMDuckMultiplier(float InMultiplier, float FadeDuration = 0.25f);

	/** Called after the world's slow-motion multiplier changes. */
	void UpdateBossSoundTimeDilation(UWorld* World);

private:
	friend class UTerMusicRegionSubsystem;

	// --- 월드 음악 재생 -----------------------------
	bool PlayWorldMusic(UWorld* World, USoundBase* Music, float FadeIn, float FadeOut);
	USoundBase* FindSound(FGameplayTag SoundTag);
	/** SpawnAttached body; parameters are applied before Play so the first trigger sees them. */
	UAudioComponent* SpawnAttachedWithParameters(USoundBase* Sound, USceneComponent* Component, FName SocketName,
		float VolumeMultiplier, float PitchMultiplier, TArray<FAudioParameter>&& Parameters, float FadeInTime = 0.f);
	void TrackBossSound(FGameplayTag SoundTag, UAudioComponent* Component);
	TArray<TWeakObjectPtr<UAudioComponent>> BossSoundComponents;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<USoundBase>> SoundsByTag;

	UPROPERTY(Transient)
	TArray<FTerSoundCatalogRegistration> RegisteredCatalogs;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentBGMComponent;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FadingBGMComponent;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentAmbientComponent;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FadingAmbientComponent;

	FGameplayTag CurrentMusicTag;
	TSet<FGameplayTag> ReportedMissingTags;
	float BGMDuckMultiplier = 1.0f;
};
