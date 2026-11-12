#pragma once

#include "CoreMinimal.h"
#include "World/Objective/TerObjectiveSignal.h"
#include "TerEventUIPayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowPopupPayload
{
	GENERATED_BODY()

	/** UI-owned content identifier; may identify training or any other popup content. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Popup Action")
	FName PopupId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventTrackObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FTerObjectiveSignal Signal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action", meta=(ClampMin="1"))
	int32 TargetCount = 1;

	/** Dialogue's payload codec supports FString, not FText. Converted only for presentation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FString DisplayName;
};
