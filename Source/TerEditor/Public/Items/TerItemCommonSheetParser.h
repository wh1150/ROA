// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GoogleSheetParserBase.h"
#include "TerItemCommonSheetParser.generated.h"

class UDataTable;

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerItemCommonSheetParser : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	TObjectPtr<UDataTable> TargetTable;

protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
