// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerItemCommonSheetParser.h"
#include "Items/TerItemRowData.h"

UScriptStruct* UTerItemCommonSheetParser::GetExpectedRowStruct() const
{
	return FTerItemCommonRow::StaticStruct();
}
