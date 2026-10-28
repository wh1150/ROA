// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerEquipmentEffectSheetParser.h"
#include "Items/TerItemRowData.h"

UScriptStruct* UTerEquipmentEffectSheetParser::GetExpectedRowStruct() const
{
	return FTerEquipmentEffectRow::StaticStruct();
}

void UTerEquipmentEffectSheetParser::ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const
{
	const auto& Row = *static_cast<const FTerEquipmentEffectRow*>(RowData);
	WarnMissingCommonRow(CommonTable, Row.ItemRowName, Reader);
	WarnUnknownDescriptionArguments(Row.Description, FTerEquipmentEffectRow::GetDescriptionArgumentNames(), Reader);
}
