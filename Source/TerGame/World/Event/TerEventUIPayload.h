#pragma once

#include "CoreMinimal.h"
#include "TerEventUIPayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowPopupPayload
{
	GENERATED_BODY()

	/** UI-owned content identifier; may identify training or any other popup content. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Popup Action")
	FName PopupId;
};
