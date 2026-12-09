#include "Sound/TerMusicRegionSubsystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "Sound/SoundBase.h"
#include "Sound/TerMusicRegion.h"
#include "Sound/TerSoundSubsystem.h"

bool UTerMusicRegionSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTerMusicRegionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (UGameInstance* Instance = InWorld.GetGameInstance(); Instance && InWorld.GetNetMode() != NM_DedicatedServer)
	{
		Instance->GetOnPawnControllerChanged().AddUniqueDynamic(this, &ThisClass::OnPawnControllerChanged);
		QueueRefresh();
	}
}

void UTerMusicRegionSubsystem::QueueRefresh()
{
	if (!bEndingWorld && !GetWorld()->bIsTearingDown && !RefreshTimer.IsValid())
	{
		// 같은 이동에서 여러 박스가 만드는 이벤트를 한 번만 반영한다.
		RefreshTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::FlushRefresh);
	}
}

void UTerMusicRegionSubsystem::FlushRefresh()
{
	RefreshTimer.Invalidate();
	RefreshMusic();
}

void UTerMusicRegionSubsystem::NotifyOverlap(const AActor* OtherActor)
{
	if (OtherActor && OtherActor == GetLocalPawn())
	{
		QueueRefresh();
	}
}

void UTerMusicRegionSubsystem::OnPawnControllerChanged(APawn* Pawn, AController* Controller)
{
	if (Pawn && Pawn->GetWorld() == GetWorld()
		&& (Pawn == ObservedPawn.Get() || (Controller && Controller->IsLocalPlayerController())))
	{
		QueueRefresh();
	}
}

void UTerMusicRegionSubsystem::ObserveRestTag(UAbilitySystemComponent* AbilitySystem)
{
	if (ObservedRestAbilitySystem.Get() == AbilitySystem)
	{
		return;
	}

	if (UAbilitySystemComponent* Previous = ObservedRestAbilitySystem.Get())
	{
		Previous->UnregisterGameplayTagEvent(RestTagListener, TerPlayerTags::State_Action_Rest);
	}
	RestTagListener.Reset();
	ObservedRestAbilitySystem = AbilitySystem;
	if (AbilitySystem)
	{
		RestTagListener = AbilitySystem->RegisterGameplayTagEvent(TerPlayerTags::State_Action_Rest)
			.AddUObject(this, &ThisClass::OnRestTagChanged);
	}
}

void UTerMusicRegionSubsystem::OnRestTagChanged(FGameplayTag Tag, int32 Count)
{
	QueueRefresh();
}

void UTerMusicRegionSubsystem::NotifyCatalogChanged()
{
	if (BossTag.IsValid())
	{
		QueueRefresh();
	}
}

bool UTerMusicRegionSubsystem::SetBossMusic(APawn* Pawn, FGameplayTag Tag, float FadeIn, float FadeOut)
{
	if (bEndingWorld || !Pawn || Pawn != GetLocalPawn())
	{
		return false;
	}

	BossMusicPawn = Pawn;
	BossTag = Tag;
	BossFadeIn = FadeIn;
	BossFadeOut = FadeOut;
	RefreshMusic();
	return true;
}

void UTerMusicRegionSubsystem::ClearBossMusic(const APawn* Pawn)
{
	if (!bEndingWorld && BossMusicPawn.Get() == Pawn)
	{
		BossMusicPawn.Reset();
		BossTag = FGameplayTag();
		RefreshMusic();
	}
}

APawn* UTerMusicRegionSubsystem::GetLocalPawn() const
{
	const UGameInstance* Instance = GetWorld()->GetGameInstance();
	const APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	return Controller ? Controller->GetPawn() : nullptr;
}

void UTerMusicRegionSubsystem::RefreshMusic()
{
	if (bEndingWorld || GetWorld()->bIsTearingDown)
	{
		return;
	}

	APawn* Pawn = GetLocalPawn();
	ObservedPawn = Pawn;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	ObserveRestTag(AbilitySystem);
	if (!Pawn || BossMusicPawn.Get() != Pawn)
	{
		BossMusicPawn.Reset();
		BossTag = FGameplayTag();
	}
	UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this);
	if (!Sound)
	{
		return;
	}

	bool bSuppressCombatMusic = AbilitySystem && AbilitySystem->GetAvatarActor() == Pawn
		&& AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest);
	ATerMusicRegion* Best = nullptr;
	if (Pawn)
	{
		TArray<UPrimitiveComponent*> Overlaps;
		Pawn->GetOverlappingComponents(Overlaps);
		for (const UPrimitiveComponent* Component : Overlaps)
		{
			ATerMusicRegion* Region = Component ? Cast<ATerMusicRegion>(Component->GetOwner()) : nullptr;
			if (!IsValid(Region) || !Region->IsMusicBounds(Component))
			{
				continue;
			}

			bSuppressCombatMusic |= Region->bSuppressCombatMusic;
			if (!Region->Music.IsNull() && (!Best || Region->Priority > Best->Priority
					|| (Region->Priority == Best->Priority && Region == SelectedRegion.Get())))
			{
				Best = Region;
			}
		}
	}

	if (!bSuppressCombatMusic && BossTag.IsValid())
	{
		if (USoundBase* BossSound = Sound->FindSound(BossTag))
		{
			CancelRegionLoad();
			Transition(*Sound, BossSound, BossFadeIn, BossFadeOut, true);
			return;
		}
	}

	SelectedRegion = Best;
	if (!Best)
	{
		CancelRegionLoad();
		Transition(*Sound, nullptr, 0.0f, 0.0f);
		return;
	}

	const FSoftObjectPath& Path = Best->Music.ToSoftObjectPath();
	if (RequestedRegionPath != Path)
	{
		CancelRegionLoad();
		RequestedRegionPath = Path;
		if (!Best->Music.IsValid())
		{
			RegionLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
				FStreamableDelegate::CreateUObject(this, &ThisClass::QueueRefresh));
		}
	}
	if (!RegionLoad || RegionLoad->HasLoadCompleted())
	{
		Transition(*Sound, Best->Music.Get(), Best->FadeInSeconds, Best->FadeOutSeconds);
		RegionLoad.Reset();
	}

	if (bSuppressCombatMusic && bPlayingCombatMusic)
	{
		Transition(*Sound, nullptr, 0.0f, 0.0f);
	}
}

void UTerMusicRegionSubsystem::Transition(UTerSoundSubsystem& Sound, USoundBase* Music, float FadeIn, float FadeOut,
	bool bCombatMusic)
{
	UAudioComponent* Current = Sound.CurrentBGMComponent;
	if (!Music)
	{
		if (Current && Current == OwnedMusic.Get())
		{
			Sound.StopMusic(ActiveFadeOut);
		}
		OwnedMusic.Reset();
		bPlayingCombatMusic = false;
		return;
	}
	if (Current && Current == OwnedMusic.Get() && Current->GetSound() == Music && Current->IsPlaying())
	{
		ActiveFadeOut = FadeOut;
		bPlayingCombatMusic = bCombatMusic;
		return;
	}
	if (Sound.PlayWorldMusic(GetWorld(), Music, FadeIn, Current && Current == OwnedMusic.Get() ? ActiveFadeOut : FadeIn))
	{
		OwnedMusic = Sound.CurrentBGMComponent.Get();
		ActiveFadeOut = FadeOut;
		bPlayingCombatMusic = bCombatMusic;
	}
}

void UTerMusicRegionSubsystem::CancelRegionLoad()
{
	if (RegionLoad)
	{
		RegionLoad->CancelHandle();
		RegionLoad.Reset();
	}
	RequestedRegionPath.Reset();
}

void UTerMusicRegionSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	bEndingWorld = true;
	InWorld.GetTimerManager().ClearTimer(RefreshTimer);
	ObserveRestTag(nullptr);
	if (UGameInstance* Instance = InWorld.GetGameInstance())
	{
		Instance->GetOnPawnControllerChanged().RemoveDynamic(this, &ThisClass::OnPawnControllerChanged);
	}
	CancelRegionLoad();
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		ActiveFadeOut = 0.0f;
		Transition(*Sound, nullptr, 0.0f, 0.0f);
	}
}
