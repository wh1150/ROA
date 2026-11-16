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

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowHintPayload
{
	GENERATED_BODY()

	/** RowName in the control hint content table. None hides the current hint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint Action")
	FName HintId;

	/** Seconds to keep the hint shown. 0 or less uses the row's Duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint Action", meta=(ClampMin="0.0", Units="s"))
	float Duration = 0.0f;
};
