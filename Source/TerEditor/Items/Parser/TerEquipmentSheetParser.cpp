// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerEquipmentSheetParser.h"
#include "Items/TerItemRowData.h"

UScriptStruct* UTerEquipmentSheetParser::GetExpectedRowStruct() const
{
	return FTerEquipmentRow::StaticStruct();
}
