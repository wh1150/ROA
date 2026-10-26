// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Containers/ArrayView.h"
#include "GoogleSheetParserBase.h"
#include "TerItemSheetParserBase.generated.h"

class UDataTable;
class UScriptStruct;
namespace SheetValidation { class FSheetRowReader; }

/** Reflects sheet columns into a candidate table, then commits only a fully valid import. */
UCLASS(Abstract, BlueprintType, EditInlineNew)
class TEREDITOR_API UTerItemSheetParserBase : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sheet")
	TObjectPtr<UDataTable> TargetTable;

protected:
	virtual UScriptStruct* GetExpectedRowStruct() const PURE_VIRTUAL(UTerItemSheetParserBase::GetExpectedRowStruct, return nullptr;);
	virtual bool OnParseComplete(FString& OutError) override;
	virtual void ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const {}

	void WarnMissingCommonRow(const UDataTable* CommonTable, FName ItemRowName, SheetValidation::FSheetRowReader& Reader) const;
	void WarnUnknownDescriptionArguments(const FText& Description, TConstArrayView<FString> AllowedNames,
		SheetValidation::FSheetRowReader& Reader) const;
};
