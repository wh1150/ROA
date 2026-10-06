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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(ClampMin="0", UIMin="0"))
	int32 Price = 0;
};

/** Placeholder row for equipment sheet identity until equipment table data is defined. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentRow : public FTableRowBase
{
	GENERATED_BODY()
};
