#pragma once

#include "CoreMinimal.h"
#include "TerQuickBarTypes.generated.h"

class UTerItemDefinition;
class UTerItemInstance;

USTRUCT(BlueprintType)
struct TERGAME_API FTerQuickBarChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	TObjectPtr<UTerItemDefinition> Definition;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	TObjectPtr<UTerItemInstance> ItemInstance;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	int32 Quantity = 0;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	bool bIsActive = false;
};
