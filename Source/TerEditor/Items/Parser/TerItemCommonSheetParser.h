// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerItemSheetParserBase.h"
#include "TerItemCommonSheetParser.generated.h"

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerItemCommonSheetParser : public UTerItemSheetParserBase
{
	GENERATED_BODY()

protected:
	virtual UScriptStruct* GetExpectedRowStruct() const override;
};
