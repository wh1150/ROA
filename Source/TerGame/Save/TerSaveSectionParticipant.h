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
 * Implementations prepare and validate incoming data without changing their runtime owner. The
 * save subsystem applies prepared data only after every registered section has succeeded.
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

	/** Migrates one version step from FromVersion to FromVersion + 1. */
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError)
	{
		OutError = FString::Printf(TEXT("No migration is available from version %d."), FromVersion);
		return false;
	}

	/** Prepares a migrated payload without changing runtime state. bResetToDefault represents a missing section. */
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) = 0;

	/** Cross-validates this prepared payload against other already-prepared sections. */
	virtual bool ValidatePreparedSaveData(FString& OutError) const = 0;

	/** Called only after every registered section has prepared and cross-validated successfully. */
	virtual void ApplyPreparedSaveData() = 0;

	/** Discards transient prepared state after failure or a completed load. */
	virtual void DiscardPreparedSaveData() = 0;
};
