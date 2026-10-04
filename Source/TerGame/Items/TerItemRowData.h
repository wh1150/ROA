// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataTable.h"
#include "TerItemRowData.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemCommonRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional))
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional))
	FText HelpText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(ClampMin="1", UIMin="1"))
	int32 MaxStackCount = 1;
};
