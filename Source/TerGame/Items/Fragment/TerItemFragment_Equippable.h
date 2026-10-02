// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/TerItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_Equippable.generated.h"

class UTerEquipmentDefinition;
class UTerItemDefinition;
class FDataValidationContext;

/** Connects an item definition to its equipment data and compatible slot type. */
UCLASS()
class TERGAME_API UTerItemFragment_Equippable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	ETerEquipmentSlot EquipmentSlot = ETerEquipmentSlot::None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UTerEquipmentDefinition> EquipmentDefinition;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
