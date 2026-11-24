#pragma once

#include "CoreMinimal.h"
#include "World/Event/TerEventRole.h"
#include "TerEventDropshipPayload.generated.h"

/** DropshipDelivery v1. The role must resolve to exactly one actor with a UTerDropshipComponent. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventDropshipPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Dropship")
	FTerEventRole DropshipRole;
};
