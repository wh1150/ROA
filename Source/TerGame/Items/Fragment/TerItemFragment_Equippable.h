// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayTagContainer.h"
#include "Items/TerItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_Equippable.generated.h"

class UTerEquipmentDefinition;

/** Connects an item definition to its equipment data and compatible slot type. */
UCLASS()
class TERGAME_API UTerItemFragment_Equippable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Equipment.Slot"))
	FGameplayTag EquipmentSlotType;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UTerEquipmentDefinition> EquipmentDefinition;
};
