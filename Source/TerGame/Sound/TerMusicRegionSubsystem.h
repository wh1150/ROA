#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "TerMusicRegionSubsystem.generated.h"

class APawn;
class AController;
class ATerMusicRegion;
class UAbilitySystemComponent;
class UAudioComponent;
class USoundBase;
class UTerSoundSubsystem;
struct FStreamableHandle;

UCLASS()
class TERGAME_API UTerMusicRegionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void QueueRefresh();
	void NotifyOverlap(const AActor* OtherActor);
	void NotifyCatalogChanged();
	bool SetBossMusic(APawn* Pawn, FGameplayTag Tag, float FadeIn, float FadeOut);
	void ClearBossMusic(const APawn* Pawn);

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;

private:
	// --- 영역 선택과 음원 전환 -----------------------------
	APawn* GetLocalPawn() const;
	UFUNCTION()
	void OnPawnControllerChanged(APawn* Pawn, AController* Controller);
	void ObserveRestTag(UAbilitySystemComponent* AbilitySystem);
	void OnRestTagChanged(FGameplayTag Tag, int32 Count);
	void FlushRefresh();
	void RefreshMusic();
	void Transition(UTerSoundSubsystem& Sound, USoundBase* Music, float FadeIn, float FadeOut, bool bCombatMusic = false);
	void CancelRegionLoad();

	TWeakObjectPtr<ATerMusicRegion> SelectedRegion;
	TWeakObjectPtr<APawn> ObservedPawn;
	TWeakObjectPtr<APawn> BossMusicPawn;
	TWeakObjectPtr<UAudioComponent> OwnedMusic;
	TWeakObjectPtr<UAbilitySystemComponent> ObservedRestAbilitySystem;
	FDelegateHandle RestTagListener;
	FTimerHandle RefreshTimer;
	FGameplayTag BossTag;
	FSoftObjectPath RequestedRegionPath;
	TSharedPtr<FStreamableHandle> RegionLoad;
	float BossFadeIn = 0.0f;
	float BossFadeOut = 0.0f;
	float ActiveFadeOut = 0.0f;
	bool bPlayingCombatMusic = false;
	bool bEndingWorld = false;
};
