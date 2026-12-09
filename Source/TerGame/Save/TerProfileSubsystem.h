#pragma once

#include "GameFramework/SaveGame.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TerProfileSubsystem.generated.h"

namespace TerProfileTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Unlock_Root);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Unlock_BossChallenge);
}

DECLARE_DELEGATE_OneParam(FTerProfileSaveCompleted, bool /*bSuccess*/);
DECLARE_MULTICAST_DELEGATE(FTerProfileReady);

/** Account-level progress kept outside the gameplay save slots (AutoSave/manual). */
UCLASS()
class TERGAME_API UTerProfileSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FGameplayTagContainer Unlocks;
};

/** Loads the local profile slot once per GameInstance; unlocks survive Continue rewinds and New Game. */
UCLASS()
class TERGAME_API UTerProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsProfileReady() const;

	/** False until the profile is ready. */
	bool IsUnlocked(FGameplayTag Unlock) const;

	/**
	 * Adds the unlock and writes the profile slot asynchronously; OnCompleted receives the write result.
	 * An existing unlock completes successfully at once, without writing.
	 * A failed write removes the unlock again, so memory always matches the file.
	 * Returns false (OnCompleted is not called) when the profile is not ready, the tag is invalid or another write is in flight.
	 */
	bool RequestUnlock(FGameplayTag Unlock, FTerProfileSaveCompleted OnCompleted);

	/** Broadcast once when the initial load finishes (a missing or unreadable slot yields an empty profile). */
	FTerProfileReady OnProfileReady;

private:
	friend struct FTerProfileTestAccess;

	void HandleLoadCompleted(const FString& LoadedSlotName, const int32 UserIndex, USaveGame* Loaded);
	void HandleSaveCompleted(const FString& SavedSlotName, const int32 UserIndex, bool bSuccess,
		FGameplayTag Unlock, FTerProfileSaveCompleted OnCompleted);

	UPROPERTY(Transient)
	TObjectPtr<UTerProfileSaveGame> Profile;

	FString SlotName = TEXT("Profile");
	bool bReady = false;
	bool bSaving = false;
	bool bShuttingDown = false;
};
