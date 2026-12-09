#include "Save/TerProfileSubsystem.h"

#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "TerLogChannels.h"

namespace TerProfileTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Unlock_Root, "Ter.Unlock", "Account-level unlocks kept in the profile slot, outside gameplay saves.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Unlock_BossChallenge, "Ter.Unlock.BossChallenge", "Boss Challenge (Meridian training) on the title menu.");
}

bool UTerProfileSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && GameInstance && !GameInstance->IsDedicatedServerInstance();
}

void UTerProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UGameplayStatics::AsyncLoadGameFromSlot(SlotName, 0,
		FAsyncLoadGameFromSlotDelegate::CreateUObject(this, &ThisClass::HandleLoadCompleted));
}

void UTerProfileSubsystem::Deinitialize()
{
	bShuttingDown = true;
	bReady = false;
	OnProfileReady.Clear();
	Profile = nullptr;
	Super::Deinitialize();
}

bool UTerProfileSubsystem::IsProfileReady() const
{
	return bReady && !bShuttingDown;
}

bool UTerProfileSubsystem::IsUnlocked(const FGameplayTag Unlock) const
{
	if (!IsProfileReady() || !Profile || !Unlock.IsValid())
	{
		return false;
	}

	return Profile->Unlocks.HasTagExact(Unlock);
}

bool UTerProfileSubsystem::RequestUnlock(const FGameplayTag Unlock, FTerProfileSaveCompleted OnCompleted)
{
	if (!IsProfileReady() || !Profile || !Unlock.IsValid() || bSaving)
	{
		return false;
	}

	if (Profile->Unlocks.HasTagExact(Unlock))
	{
		OnCompleted.ExecuteIfBound(true);
		return true;
	}

	Profile->Unlocks.AddTag(Unlock);
	bSaving = true;
	UGameplayStatics::AsyncSaveGameToSlot(Profile, SlotName, 0,
		FAsyncSaveGameToSlotDelegate::CreateUObject(this, &ThisClass::HandleSaveCompleted, Unlock, OnCompleted));
	return true;
}

void UTerProfileSubsystem::HandleLoadCompleted(const FString& LoadedSlotName, const int32 UserIndex, USaveGame* Loaded)
{
	if (bShuttingDown || bReady)
	{
		return;
	}

	Profile = Cast<UTerProfileSaveGame>(Loaded);
	if (!Profile)
	{
		// No slot yet (first run) or an unreadable one: start empty; the first unlock writes a fresh file.
		Profile = NewObject<UTerProfileSaveGame>(this);
	}

	bReady = true;
	OnProfileReady.Broadcast();
	OnProfileReady.Clear();
}

void UTerProfileSubsystem::HandleSaveCompleted(const FString& SavedSlotName, const int32 UserIndex, const bool bSuccess,
	const FGameplayTag Unlock, FTerProfileSaveCompleted OnCompleted)
{
	bSaving = false;
	if (bShuttingDown)
	{
		return;
	}

	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Profile: could not write slot '%s'; unlock %s was not kept."),
			*SavedSlotName, *Unlock.ToString());
		if (Profile)
		{
			Profile->Unlocks.RemoveTag(Unlock);
		}
	}

	OnCompleted.ExecuteIfBound(bSuccess);
}
