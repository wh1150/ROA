#pragma once

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/TerItemGrant.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "TerItemMessages.generated.h"

class ATerPlayerState;

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemAcquiredMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<ATerPlayerState> PlayerState;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TArray<FTerItemGrant> Items;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	int32 Nux = 0;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<ATerPlayerState> PlayerState;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	FTerEquipmentSlot Slot;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<UTerItemInstance> PreviousItem;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<UTerItemInstance> CurrentItem;
};

/** Current inventory can be read through GetInventoryEntries after subscribing. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerInventoryChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<ATerPlayerState> PlayerState;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	ETerInventoryChangeType ChangeType = ETerInventoryChangeType::Added;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	TObjectPtr<UTerItemInstance> ItemInstance;

	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	int32 InventoryIndex = INDEX_NONE;

	/** Zero for Removed; the removed instance may still retain its previous stack. */
	UPROPERTY(BlueprintReadOnly, Category="Item|Message")
	int32 StackCount = 0;
};
