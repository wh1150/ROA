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

/** Runtime equipment values; Google Sheet columns/import are configured separately. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="0", UIMin="0"))
	float PowerCost = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment|Stats")
	float AttackPower = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment|Stats")
	float ImpactPower = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment|Stats")
	float MaxHealth = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment|Stats")
	float MaxPoise = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment|Stats")
	float MaxRegenerativeArmor = 0.0f;
};
