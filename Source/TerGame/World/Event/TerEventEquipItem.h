#pragma once

#include "CoreMinimal.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerEventEquipItem.generated.h"

class APawn;
class UTerItemDefinition;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventEquipItemPayload
{
	GENERATED_BODY()

	/** Must already be owned. This Action never grants or synchronously loads an item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equip Item Action")
	TSoftObjectPtr<UTerItemDefinition> ItemDefinition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equip Item Action")
	FTerEquipmentSlot Slot;
};

namespace TerEventEquipItem
{
	/** Returns EquipItem's request acceptance, including its existing asynchronous Equipped bundle path. */
	TERGAME_API bool Execute(APawn* Player, const FTerEventEquipItemPayload& Payload, FText& Error);
}
