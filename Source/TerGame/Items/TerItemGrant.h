#pragma once

#include "CoreMinimal.h"
#include "TerItemGrant.generated.h"

class UTerItemDefinition;

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	TObjectPtr<UTerItemDefinition> Definition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(ClampMin="1"))
	int32 Quantity = 1;
};
