// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerConsumableSheetParser.h"
#include "Items/TerItemRowData.h"

UScriptStruct* UTerConsumableSheetParser::GetExpectedRowStruct() const
{
	return FTerConsumableEffectRow::StaticStruct();
}

void UTerConsumableSheetParser::ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const
{
	const auto& Row = *static_cast<const FTerConsumableEffectRow*>(RowData);
	WarnMissingCommonRow(CommonTable, Row.ItemRowName, Reader);
}
