// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_Equippable.generated.h"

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

	/** Allows other instances with the same common RowName to be equipped together. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	bool bAllowDuplicateRowName = false;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
