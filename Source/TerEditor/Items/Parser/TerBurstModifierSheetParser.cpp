// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerBurstModifierSheetParser.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"

UScriptStruct* UTerBurstModifierSheetParser::GetExpectedRowStruct() const
{
	return FTerBurstModifierRow::StaticStruct();
}

void UTerBurstModifierSheetParser::ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const
{
	const auto& Row = *static_cast<const FTerBurstModifierRow*>(RowData);
	WarnUnknownDescriptionArguments(Row.Description, FTerBurstModifierRow::GetDescriptionArgumentNames(), Reader);
}
