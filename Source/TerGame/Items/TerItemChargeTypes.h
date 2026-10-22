#pragma once

#include "Engine/DataTable.h"
#include "Items/TerItemRuntimeState.h"
#include "TerItemChargeTypes.generated.h"

class UTerInventoryManagerComponent;
class UTerItemInstance;

/** Rows are named 0, 1, ... without gaps; each potion kind references its own table. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerItemChargeStageRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge", meta=(ClampMin="1"))
	int32 MaxCharges = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge", meta=(ClampMin="0"))
	float HealAmount = 0.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemChargeState : public FTerItemRuntimeState
{
	GENERATED_BODY()

	/** A missing saved field means empty, never a free refill. Creation fills from the stage table. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge", meta=(ClampMin="0"))
	int32 CurrentCharges = 0;

	/** A missing saved field starts at the first stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge", meta=(ClampMin="0"))
	int32 UpgradeLevel = 0;
};

/** Sent after a committed use, refill or upgrade; creation/restore use existing inventory notifications. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerItemChargeChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Charge|Message")
	TObjectPtr<UTerInventoryManagerComponent> Inventory;

	UPROPERTY(BlueprintReadOnly, Category="Charge|Message")
	TObjectPtr<UTerItemInstance> ItemInstance;

	UPROPERTY(BlueprintReadOnly, Category="Charge|Message")
	FTerItemChargeState PreviousState;

	UPROPERTY(BlueprintReadOnly, Category="Charge|Message")
	FTerItemChargeState State;
};
