// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_Equippable.generated.h"

class UDataTable;
class UTerItemDefinition;
class FDataValidationContext;

/** Declares the compatible equipment slot type. */
UCLASS()
class TERGAME_API UTerItemFragment_Equippable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

	virtual void GetProvidedActions(FGameplayTagContainer& OutActions) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Item.Equipment.Slot"))
	FGameplayTag SlotType;

	/** Optional cost table keyed by the owning ItemDefinition common RowName; absent means zero. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Data", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerEquipmentRow"))
	TObjectPtr<UDataTable> EquipmentTable;

	bool GetPowerCost(const UTerItemDefinition& Definition, float& OutCost, FString& OutError) const;

	/** Allows other instances with the same common RowName to be equipped together. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	bool bAllowDuplicateRowName = false;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
