// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Save/TerSaveMessages.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "LoadingProcessInterface.h"
#include "Save/TerSaveSectionParticipant.h"

#include "TerSaveGameSubsystem.generated.h"

struct FStreamableHandle;

DECLARE_MULTICAST_DELEGATE(FTerRuntimeLoadStarted);
DECLARE_MULTICAST_DELEGATE(FTerSaveSectionsApplied);
DECLARE_DELEGATE_RetVal(bool, FTerCanStartRuntimeLoad);

UENUM(BlueprintType)
enum class ETerSaveReason : uint8
{
	Manual,
	Auto
};

/**
 * Owns local development save files for the current game instance.
 */
UCLASS()
class TERGAME_API UTerSaveGameSubsystem : public UGameInstanceSubsystem, public ILoadingProcessInterface
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldShowLoadingScreen(FString& OutReason) const override;

	/** Registers a weak UObject-owned save section. Duplicate Category.Section keys are rejected. */
	bool RegisterSaveSectionParticipant(UObject* Participant);
	void UnregisterSaveSectionParticipant(UObject* Participant);
	bool IsSaveSectionParticipantRegistered(const UObject* Participant) const;

	/**
	 * Opens the runtime after participants are ready. A queued load is accepted asynchronously under screen cover.
	 * An isolated runtime drops any queued load and rejects every save until it ends.
	 */
	bool BeginRuntime(UObject* RuntimeOwner, bool bIsolateFromSaveData = false);
	void EndRuntime(UObject* RuntimeOwner);

	/** True while the open runtime neither loads nor writes save data (for example, the boss challenge). */
	bool IsRuntimeSaveIsolated() const;

	/** Queues a menu-selected save to load after the next gameplay runtime opens. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestLoadForNextRuntime(const FString& SlotName);

	bool HasAutoSave() const;
	static const FString& GetAutoSaveSlotName();
	bool ReadSlotSection(const FString& SlotName, FName Category, FName Section,
		FString& OutJson, int32& OutVersion) const;

	bool HasPendingLoadForNextRuntime() const { return PendingLoadSlotName.IsSet(); }
	void ClearPendingLoadForNextRuntime() { PendingLoadSlotName.Reset(); }

	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool IsRuntimeReady() const;

	/** True while an accepted runtime load is waiting or executing. */
	bool IsRuntimeLoadPending() const { return RuntimeLoadPhase != ERuntimeLoadPhase::Idle; }

	/** Native lifecycle hooks; operation results still use the existing completion messages. */
	FTerRuntimeLoadStarted OnRuntimeLoadStarted;
	/** All sections are applied/discarded, while the runtime loading screen is still held. */
	FTerSaveSectionsApplied OnSaveSectionsApplied;
	/** Optional world-owned admission gate, evaluated before accepting a runtime load. */
	FTerCanStartRuntimeLoad CanStartRuntimeLoad;
	/** Runtime-only presentation barrier. Acquire on load start; release after all sections and player placement are ready. */
	bool HoldRuntimeLoadPresentation(UObject* Owner);
	void CompleteRuntimeLoadPresentation(UObject* Owner, bool bSuccess);

	/** Returns the last queued-load failure after gameplay travel so the destination menu can present it. */
	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool GetLastPendingLoadFailure(FTerSaveOperationCompletedMessage& OutFailure) const;

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	void ClearLastPendingLoadFailure();

	/** Broadcast after a queued menu load fails. Listen to Ter.Save.Message.LoadCompleted for failure details. */
	UPROPERTY(BlueprintAssignable, Category = "Ter|Save")
	FTerPendingLoadFailed OnPendingLoadFailed;

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestManualSave();

	/** Saves to the specified managed manual slot, where SlotIndex is in the [1, 10] range. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestManualSaveToSlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestAutoSave();

	/** Caller allocates a nonzero ID before subscribing/requesting, including synchronous rejection. */
	bool RequestAutoSaveWithId(FGuid RequestId);

	/** Returns true when accepted. The existing load-completed message reports the eventual result. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool LoadSave(const FString& SlotName);

	/** Accepts a load of managed manual slot [1, 10]; true does not mean load success. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool LoadSaveSlot(int32 SlotIndex);

	/** Accepts a load of the newest automatic or managed manual save; completion is reported by message. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool LoadMostRecentSave();

	/** Returns the newest file timestamp (UTC) of a managed manual slot in the [1, 10] range. False when the slot is empty. */
	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool GetManualSlotTimestamp(int32 SlotIndex, FDateTime& OutSavedAtUtc) const;

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool DumpSave(const FString& SlotName) const;

	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool IsSaveInProgress() const;

	/** Development-only entry point used by console commands. */
	bool RequestManualSaveForDebug(int32 SlotIndex = INDEX_NONE);
	bool LoadSaveForDebug(const FString& SlotName);

private:
	struct FPendingSaveRequest
	{
		ETerSaveReason Reason = ETerSaveReason::Manual;
		FString SlotName;
		FGameplayTag RequestReason;
		FGameplayTag SaveDataReason;
		FGuid RequestId;
	};

	struct FSaveFileMetadata
	{
		FDateTime SavedAtUtc;
		FGameplayTag SaveDataReason;
	};

	struct FRegisteredSaveSection
	{
		FName Category;
		FName Section;
		TWeakObjectPtr<UObject> Participant;
	};

	struct FPreparedSaveSection
	{
		FRegisteredSaveSection RegisteredSection;
		FString DataJson;
		bool bResetToDefault = false;
	};

	struct FSaveLoadCandidate
	{
		FSaveFileMetadata Metadata;
		TArray<FPreparedSaveSection> Sections;
		FTerSaveAssetRequests Assets;
		TSharedPtr<FStreamableHandle> Handle;
		bool bFromBackup = false;
	};

	enum class ERuntimeLoadPhase : uint8
	{
		Idle,
		WaitingForScreen,
		ReadingCandidate,
		WaitingForAssets,
		Applying,
		WaitingForPresentation
	};

	bool RequestSave(FPendingSaveRequest Request);
	bool RequestRuntimeLoad(const FString& SlotName, FGameplayTag RequestReason);
	bool TickRuntimeLoad(float DeltaTime);
	void ClearRuntimeLoad();
	void CancelRuntimeLoad();
	void FinishRuntimeLoad();
	bool FailRuntimeLoadCandidate(const FString& Error, ETerSaveFailureReason FailureReason);
	bool StartSaveLoadCandidate(const FString& SlotName, bool bFromBackup, FSaveLoadCandidate& Candidate, FString& OutError, ETerSaveFailureReason& OutFailureReason) const;
	bool PrepareSaveLoadCandidate(const FSaveLoadCandidate& Candidate, FString& OutError) const;
	void ClearSaveLoadCandidate(FSaveLoadCandidate& Candidate) const;
	FTerSaveOperationCompletedMessage MakeLoadCompletion(const FString& SlotName, FGameplayTag RequestReason,
		const FSaveLoadCandidate& Candidate, ETerSaveFailureReason FailureReason, const FString& Error) const;
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	bool RejectLoadBusy(ETerSaveOperation Operation, const FString& SlotName, FGameplayTag RequestReason, FGuid RequestId = FGuid());
	bool RejectSavingDisabled(const FPendingSaveRequest& Request);
	bool RequestManualSaveToSlotInternal(int32 SlotIndex, FGameplayTag RequestReason);
	bool ValidateLoadRequest(const FString& SlotName, FGameplayTag RequestReason);
	bool StartSave(const FPendingSaveRequest& Request);
	void HandleSaveCompleted(const FPendingSaveRequest& Request, const FString& SlotName, const FDateTime& SavedAtUtc, bool bSuccess, ETerSaveFailureReason FailureReason, const FString& Message);
	void BroadcastSaveOperationCompleted(const FTerSaveOperationCompletedMessage& Message);

	bool BuildSaveJson(const FPendingSaveRequest& Request, const FString& SlotName, FDateTime& OutSavedAtUtc,
		FString& OutJson, bool& bOutBackUpMainFile, FString& OutError) const;
	bool ParseSaveJson(const FString& Json, FSaveFileMetadata& OutMetadata, TArray<FPreparedSaveSection>& OutPreparedSections, FString& OutError) const;
	bool PrepareAndValidateSaveSections(const TArray<FPreparedSaveSection>& PreparedSections, FString& OutError) const;
	void ApplyPreparedSaveSections(const TArray<FPreparedSaveSection>& PreparedSections);
	void DiscardPreparedSaveSections(const TArray<FPreparedSaveSection>& PreparedSections) const;
	void GetSortedRegisteredSaveSections(TArray<FRegisteredSaveSection>& OutSections) const;
	void RemoveInvalidSaveSectionParticipants();
	static FString MakeSaveSectionKey(FName Category, FName Section);
	static bool IsValidSaveSectionName(FName Name);
	bool ReadSaveJson(const FString& SlotName, FString& OutJson, FString& OutError) const;
	bool ReadJsonFile(const FString& Path, FString& OutJson, FString& OutError) const;

	FString GetSaveDirectory() const;
	FString GetSavePath(const FString& SlotName) const;
	FString GetBackupPath(const FString& SlotName) const;
	FString GetTemporaryPath(const FString& SlotName) const;
	bool TryAllocateManualSlotName(FString& OutSlotName) const;
	static FString GetManualSlotName(int32 SlotIndex);
	static int32 GetManualSlotIndex(const FString& SlotName);
	bool IsValidSlotName(const FString& SlotName) const;
	bool RejectRuntimeNotReady(ETerSaveOperation Operation, const FString& SlotName, FGameplayTag RequestReason, FGameplayTag SaveDataReason, FGuid RequestId = FGuid());

	bool bSaveInProgress = false;
	bool bDeinitialized = false;
	ERuntimeLoadPhase RuntimeLoadPhase = ERuntimeLoadPhase::Idle;
	/** Guards only synchronous collection/apply stacks; never set while waiting for assets. */
	bool bExecutingRuntimeLoad = false;
	FSaveLoadCandidate RuntimeLoadCandidate;
	FString RuntimeLoadPrimaryError;
	FString RuntimeLoadSlot;
	FGameplayTag RuntimeLoadReason;
	TWeakObjectPtr<UObject> RuntimeLoadOwner;
	TWeakObjectPtr<UWorld> RuntimeLoadWorld;
	TWeakObjectPtr<class ULoadingScreenManager> RuntimeLoadingManager;
	FTSTicker::FDelegateHandle RuntimeLoadTicker;
	FDelegateHandle WorldCleanupHandle;
	TOptional<uint64> LoadingScreenObservedFrame;
	TOptional<FTerSaveOperationCompletedMessage> RuntimeLoadCompletion;
	TWeakObjectPtr<UObject> RuntimeOwner;
	TOptional<FString> PendingLoadSlotName;
	TOptional<FPendingSaveRequest> PendingSaveRequest;
	TOptional<FTerSaveOperationCompletedMessage> LastPendingLoadFailure;
	TArray<FRegisteredSaveSection> SaveSectionParticipants;
	bool bCapturingPendingLoadFailure = false;
	bool bRuntimeLoadFromQueue = false;
	bool bRuntimeSaveIsolated = false;
	bool bRuntimeLoadPresentationFailed = false;
	TWeakObjectPtr<UObject> RuntimeLoadPresentationOwner;
};
