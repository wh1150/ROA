// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerItemSheetParserBase.h"
#include "TerBurstModifierSheetParser.generated.h"

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerBurstModifierSheetParser : public UTerItemSheetParserBase
{
	GENERATED_BODY()

protected:
	virtual UScriptStruct* GetExpectedRowStruct() const override;
	virtual void ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const override;
};
