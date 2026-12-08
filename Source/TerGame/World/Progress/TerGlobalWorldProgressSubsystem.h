#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Save/TerSaveSectionParticipant.h"
#include "World/Progress/TerWorldProgressTypes.h"
#include "TerGlobalWorldProgressSubsystem.generated.h"

class UTerSaveGameSubsystem;
struct FTerSaveOperationCompletedMessage;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerGlobalProgressSnapshotReady, bool /* bNewSnapshot */);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTerGlobalProgressChanged, ETerWorldProgressChange, const FString&, const FTerWorldProgressKey&);

/** Game-session state only. Actor references, ignore settings and BP access remain world-owned. */
UCLASS()
class TERGAME_API UTerGlobalWorldProgressSubsystem : public UGameInstanceSubsystem, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	bool RegisterSaveSection();
	void EnsureSessionStarted();
	bool StartNewGame();
	void EndGameplaySession();
	bool IsProgressReady() const { return bSessionActive && bSnapshotReady; }
	bool IsCompleted(const FString& MapPackage, const FTerWorldProgressKey& Key) const;
	bool RecordCompleted(const FString& MapPackage, const FTerWorldProgressKey& Key);
	bool SetLastRest(const FString& MapPackage, FGuid Id);
	const FTerWorldProgressRestPoint& GetLastRest() const { return LastRest; }
	bool ReadLastRestFromSlot(const FString& SlotName, FTerWorldProgressRestPoint& OutRestPoint) const;
	/** Records the persistent map a level transition is about to open, so Continue resumes there. */
	bool SetCurrentMap(const FString& MapPackage);
	bool ReadCurrentMapFromSlot(const FString& SlotName, FString& OutMapPackage) const;

	FTerGlobalProgressSnapshotReady OnSnapshotReady;
	FTerGlobalProgressChanged OnProgressChanged;

	virtual FName GetSaveCategory() const override { return FName(TEXT("World")); }
	virtual FName GetSaveSectionName() const override { return FName(TEXT("Progress")); }
	virtual int32 GetSaveSectionVersion() const override
	{
		return 4;
	}
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError) override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

private:
	friend class UTerWorldProgressSubsystem;

	bool ReadSaveDataFromSlot(const FString& SlotName, FTerGlobalWorldProgressSaveData& OutData) const;
	int32 GetDropCount(const FString& MapPackage, const FString& DropKey) const;
	void RecordDrop(const FString& MapPackage, const FString& DropKey);

	void HandleRuntimeLoadStarted();
	void HandleSaveSectionsApplied();
	void HandleLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	void ResetSession(bool bStartSession);

	TWeakObjectPtr<UTerSaveGameSubsystem> SaveSubsystem;
	FDelegateHandle LoadStartedHandle;
	FDelegateHandle SectionsAppliedHandle;
	FGameplayMessageListenerHandle LoadCompletedHandle;
	TMap<FString, TSet<FTerWorldProgressKey>> CompletedByMap;
	TMap<FString, TMap<FString, int32>> DropCountsByMap;
	uint64 DropSnapshotGeneration = 0;
	FTerWorldProgressRestPoint LastRest;
	FString CurrentMap;
	TOptional<FTerGlobalWorldProgressSaveData> PreparedData;
	bool bSessionActive = false;
	bool bSnapshotReady = false;
};
