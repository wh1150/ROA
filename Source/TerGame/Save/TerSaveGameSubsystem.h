// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Save/TerSaveSectionParticipant.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "TerSaveGameSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETerSaveReason : uint8
{
	Manual,
	Auto
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSaveOperationCompleted, bool, bSuccess, const FString&, Message);

USTRUCT()
struct FTerDebugDummySaveData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Value = 0;

	UPROPERTY()
	int32 Revision = 2;
};

/**
 * Owns local development save files for the current game instance.
 */
UCLASS()
class TERGAME_API UTerSaveGameSubsystem : public UGameInstanceSubsystem, public ITerSaveSectionParticipant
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

	UFUNCTION(BlueprintCallable, Category = "Ter|Save")
	void SetDummyValue(int32 InDummyValue);

	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	int32 GetDummyValue() const;

	UFUNCTION(BlueprintPure, Category = "Ter|Save")
	bool IsSaveInProgress() const;

	UPROPERTY(BlueprintAssignable, Category = "Ter|Save")
	FTerSaveOperationCompleted OnSaveCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Ter|Save")
	FTerSaveOperationCompleted OnLoadCompleted;

private:
	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool ValidateSaveData(const FString& DataJson, FString& OutError) const override;
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError) override;
	virtual void ApplySaveData(const FString& DataJson) override;
	virtual void ResetSaveDataToDefault() override;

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
	void ApplyPreparedSaveSections(const TArray<FPreparedSaveSection>& PreparedSections);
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

	int32 DummyValue = 0;
	bool bSaveInProgress = false;
	TOptional<FPendingSaveRequest> PendingSaveRequest;
	TArray<FRegisteredSaveSection> SaveSectionParticipants;
};
