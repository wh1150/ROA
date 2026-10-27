// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerItemSheetParserBase.h"
#include "TerEquipmentSheetParser.generated.h"

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerEquipmentSheetParser : public UTerItemSheetParserBase
{
	GENERATED_BODY()

protected:
	virtual UScriptStruct* GetExpectedRowStruct() const override;
};
