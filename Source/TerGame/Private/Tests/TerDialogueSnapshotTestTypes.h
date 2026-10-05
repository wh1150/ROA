#pragma once

#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/SaveGame.h"
#include "TerDialogueSnapshotTestTypes.generated.h"

UCLASS(NotBlueprintable, HideDropdown)
class UTerDialogueSnapshotTestSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame)
	FTerDialogueSnapshot Snapshot;
};

UCLASS(NotBlueprintable, HideDropdown)
class UTerDialogueSnapshotTestProvider : public UTerDialogueValueMapProvider
{
	GENERATED_BODY()
public:
	UTerDialogueSnapshotTestProvider()
	{
		FTerDialogueProvidedValueDescriptor Descriptor;
		Descriptor.ValueKey = TEXT("PlayerName");
		Descriptor.ValueType = ENKMTextFormatArgumentType::Text;
		DeclaredValues.Add(Descriptor);
	}
};

UCLASS(NotBlueprintable, HideDropdown)
class UTerDialogueSnapshotTestEvents : public UObject, public ITerDialogueActionHandler
{
	GENERATED_BODY()
public:
	UPROPERTY()
	TObjectPtr<UTerDialogueRunner> Runner;
	int32 ActionCount = 0;
	int32 LineCount = 0;
	int32 FailureCount = 0;
	FText LastError;
	bool bPending = false;
	bool bContinueOnLine = false;
	UFUNCTION()
	void LineReady(const FTerDialogueLineViewData& Line)
	{
		++LineCount;
		if (bContinueOnLine) { Runner->ContinueDialogue(); }
	}
	UFUNCTION()
	void Failed(FText Error) { ++FailureCount; LastError = Error; }
	virtual ETerDialogueActionResult ExecuteDialogueAction_Implementation(UTerDialogueRunner* InRunner, FName ActionId,
		const TArray<FTerDialogueMetadataValue>& Parameters, FText& OutError) override
	{
		++ActionCount;
		return bPending ? ETerDialogueActionResult::Pending : ETerDialogueActionResult::Succeeded;
	}
};
