#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "TerMusicRegionSubsystem.generated.h"

class APawn;
class ATerMusicRegion;
class UAudioComponent;
class USoundBase;
class UTerSoundSubsystem;
struct FStreamableHandle;

UCLASS()
class TERGAME_API UTerMusicRegionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterRegion(ATerMusicRegion* Region);
	void UnregisterRegion(ATerMusicRegion* Region);
	bool SetBossMusic(APawn* Pawn, FGameplayTag Tag, float FadeIn, float FadeOut);
	void ClearBossMusic(const APawn* Pawn);

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;

private:
	// --- 영역 선택과 음원 전환 -----------------------------
	const APawn* GetLocalPawn() const;
	void UpdateTimer();
	void RefreshMusic();
	void Transition(UTerSoundSubsystem& Sound, USoundBase* Music, float FadeIn, float FadeOut);
	void CancelRegionLoad();

	static constexpr float RegionCheckIntervalSeconds = 0.1f;
	TArray<TWeakObjectPtr<ATerMusicRegion>> Regions;
	TWeakObjectPtr<ATerMusicRegion> SelectedRegion;
	TWeakObjectPtr<APawn> BossMusicPawn;
	TWeakObjectPtr<UAudioComponent> OwnedMusic;
	FTimerHandle RefreshTimer;
	FGameplayTag BossTag;
	FSoftObjectPath RequestedRegionPath;
	TSharedPtr<FStreamableHandle> RegionLoad;
	float BossFadeIn = 0.0f;
	float BossFadeOut = 0.0f;
	float ActiveFadeOut = 0.0f;
	bool bEndingWorld = false;
};
