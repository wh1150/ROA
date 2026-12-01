// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Containers/ArrayView.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "Items/TerItemGrade.h"
#include "TerItemRowData.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemCommonRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional, SheetOptional))
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional, SheetOptional))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Text", meta=(DataTableImportOptional, SheetOptional))
	FText HelpText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(ClampMin="1", UIMin="1"))
	int32 MaxStackCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(ClampMin="0", UIMin="0"))
	int32 Price = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	bool bSellable = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	bool bRemovalBlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(DataTableImportOptional, SheetOptional))
	ETerItemGrade Grade = ETerItemGrade::Common;
};

/** One general-consumable (item, effect) pair; rechargeable potion levels use a separate table. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerConsumableEffectRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Consumable")
	FName ItemRowName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Consumable", meta=(Categories="Ter.Item.Effect"))
	FGameplayTag EffectTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Consumable")
	float Magnitude = 0.0f;
};

/** Runtime equipment values; the sheet parser maps reflected property names to columns. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Item.Equipment.Slot"))
	FGameplayTag SlotType;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="0", UIMin="0"))
	float PowerCost = 0.0f;
};

/** One equipment (item, effect) pair, explicitly selected by an effect entry. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Case-sensitive names shared by runtime formatting and sheet import validation. */
	static TConstArrayView<FString> GetDescriptionArgumentNames();

	/** Localizable named format: Value, Duration, MaxStack, Event. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(MultiLine=true, DataTableImportOptional, SheetOptional))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	FName ItemRowName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Item.Effect"))
	FGameplayTag EffectTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	float Magnitude = 0.0f;

	/** Event duration in seconds; zero keeps EventStack until unequip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(Units="s", DataTableImportOptional, SheetOptional))
	float Duration = 0.0f;

	/** Per equipped effect entry. Zero permits every event; cooldown is not saved. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="0", Units="s"))
	float CooldownSeconds = 0.0f;
};
