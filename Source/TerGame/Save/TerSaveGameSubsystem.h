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
 *
 * This first slice persists only Categories.Debug.Dummy. Future sections are
 * intentionally kept behind the JSON build and parse helpers below.
 */
UCLASS()
class TERGAME_API UTerSaveGameSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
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
	struct FPendingSaveRequest
	{
		ETerSaveReason Reason = ETerSaveReason::Manual;
	};

	bool RequestSave(ETerSaveReason Reason);
	void StartSave(const FPendingSaveRequest& Request);
	void HandleSaveCompleted(bool bSuccess, const FString& Message);

	FString BuildSaveJson(ETerSaveReason Reason) const;
	bool ParseSaveJson(const FString& Json, int32& OutDummyValue, FString& OutError) const;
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
};
