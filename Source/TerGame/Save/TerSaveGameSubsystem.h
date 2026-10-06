// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"

#include "TerSaveGameSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETerSaveReason : uint8
{
	Manual,
	Auto
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSaveOperationCompleted, bool, bSuccess, const FString&, Message);

/**
 * Owns local development save files for the current game instance.
 */
UCLASS()
class TERGAME_API UTerSaveGameSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Registers a weak UObject-owned save section. Duplicate Category.Section keys are rejected. */
	bool RegisterSaveSectionParticipant(UObject* Participant);
	void UnregisterSaveSectionParticipant(UObject* Participant);

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestManualSave();

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool RequestAutoSave();

	/** Loads one save file synchronously. This is rejected while an asynchronous save is writing. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool LoadSave(const FString& SlotName);

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	bool DumpSave(const FString& SlotName) const;

	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool IsSaveInProgress() const;

	UPROPERTY(BlueprintAssignable, Category = "Ter|Save")
	FTerSaveOperationCompleted OnSaveCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Ter|Save")
	FTerSaveOperationCompleted OnLoadCompleted;

private:
	struct FPendingSaveRequest
	{
		ETerSaveReason Reason = ETerSaveReason::Manual;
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

	bool RequestSave(ETerSaveReason Reason);
	void StartSave(const FPendingSaveRequest& Request);
	void HandleSaveCompleted(bool bSuccess, const FString& Message);

	bool BuildSaveJson(ETerSaveReason Reason, FString& OutJson, FString& OutError) const;
	bool ParseSaveJson(const FString& Json, TArray<FPreparedSaveSection>& OutPreparedSections, FString& OutError) const;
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
	FString AllocateManualSlotName() const;
	bool IsValidSlotName(const FString& SlotName) const;

	bool bSaveInProgress = false;
	TOptional<FPendingSaveRequest> PendingSaveRequest;
	TArray<FRegisteredSaveSection> SaveSectionParticipants;
};
