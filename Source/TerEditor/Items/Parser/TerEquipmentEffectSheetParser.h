// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerItemSheetParserBase.h"
#include "TerEquipmentEffectSheetParser.generated.h"

UCLASS(BlueprintType, EditInlineNew)
class TEREDITOR_API UTerEquipmentEffectSheetParser : public UTerItemSheetParserBase
{
	GENERATED_BODY()

public:
	/** Used only for ItemRowName warnings; does not affect runtime effect resolution. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sheet", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerItemCommonRow"))
	TObjectPtr<UDataTable> CommonTable;

protected:
	virtual UScriptStruct* GetExpectedRowStruct() const override;
	virtual void ValidateRow(const void* RowData, SheetValidation::FSheetRowReader& Reader) const override;
};
