// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayTagContainer.h"
#include "Misc/Guid.h"

#include "TerSaveMessages.generated.h"

UENUM(BlueprintType)
enum class ETerSaveOperation : uint8
{
	Save,
	Load
};

UENUM(BlueprintType)
enum class ETerSaveOperationResult : uint8
{
	Success,
	Failed,
	Rejected
};

UENUM(BlueprintType)
enum class ETerSaveFailureReason : uint8
{
	None,
	RuntimeNotReady,
	SaveInProgress,
	NoFreeManualSlot,
	InvalidSlot,
	BuildFailed,
	SaveDirectoryUnavailable,
	TemporaryWriteFailed,
	BackupFailed,
	ReplaceFailed,
	ReadFailed,
	ParseFailed,
	SectionValidationFailed,
	LoadInProgress,
	RequestSuperseded,
	SavingDisabled
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerPendingLoadFailed, const FString&, SlotName);

USTRUCT(BlueprintType)
struct TERGAME_API FTerSaveOperationCompletedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	ETerSaveOperation Operation = ETerSaveOperation::Save;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	ETerSaveOperationResult Result = ETerSaveOperationResult::Failed;

	/** Transient correlation only; never serialized to the save file. */
	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FGuid RequestId;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FString SlotName;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FGameplayTag RequestReason;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FGameplayTag SaveDataReason;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FDateTime SavedAtUtc;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	bool bHasSavedAtUtc = false;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	bool bLoadedFromBackup = false;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	ETerSaveFailureReason FailureReason = ETerSaveFailureReason::None;

	UPROPERTY(BlueprintReadOnly, Category = "Ter|Save")
	FString DiagnosticMessage;
};
