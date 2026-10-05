// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"

#include "TerSaveSectionParticipant.generated.h"

UINTERFACE()
class TERGAME_API UTerSaveSectionParticipant : public UInterface
{
	GENERATED_BODY()
};

/**
 * Supplies one independently versioned Category.Section payload to the save subsystem.
 *
 * Implementations validate all incoming data before ApplySaveData is called. ApplySaveData
 * therefore must not fail or perform validation that can leave its runtime owner partially changed.
 */
class TERGAME_API ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	virtual FName GetSaveCategory() const = 0;
	virtual FName GetSaveSectionName() const = 0;
	virtual int32 GetSaveSectionVersion() const = 0;

	/** Lower values are applied first after every section has been validated. */
	virtual int32 GetSaveLoadPriority() const
	{
		return 0;
	}

	/** Captures one JSON object represented as a string. */
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const = 0;

	/** Validates data at the participant's current version without changing runtime state. */
	virtual bool ValidateSaveData(const FString& DataJson, FString& OutError) const = 0;

	/**
	 * Migrates one version step from FromVersion to FromVersion + 1.
	 * Return false when that migration is not supported.
	 */
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError)
	{
		OutError = FString::Printf(TEXT("No migration is available from version %d."), FromVersion);
		return false;
	}

	/** Called only after every registered section has parsed, migrated, and validated successfully. */
	virtual void ApplySaveData(const FString& DataJson) = 0;

	/** Called on a successful load when this registered section is absent from the save file. */
	virtual void ResetSaveDataToDefault() = 0;
};
