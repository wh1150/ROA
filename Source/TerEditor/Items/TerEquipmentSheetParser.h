// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GoogleSheetParserBase.h"
#include "TerEquipmentSheetParser.generated.h"

class UDataTable;

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerEquipmentSheetParser : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	TObjectPtr<UDataTable> TargetTable;

protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
