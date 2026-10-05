#pragma once

#include "Engine/DataTable.h"
#include "TerSheetImportTestTypes.generated.h"

USTRUCT()
struct FTerSheetImportFailureTestRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY()
	FText SourceText;

	UPROPERTY()
	bool bRejectImport = false;

	virtual void OnPostDataImport(const UDataTable* InDataTable, FName InRowName, TArray<FString>& OutCollectedImportProblems) override
	{
		if (bRejectImport) { OutCollectedImportProblems.Add(TEXT("Injected row import failure")); }
	}
};
