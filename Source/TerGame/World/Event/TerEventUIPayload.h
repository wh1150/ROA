#pragma once

#include "CoreMinimal.h"
#include "World/Objective/TerObjectiveTypes.h"
#include "TerEventUIPayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowPopupPayload
{
	GENERATED_BODY()

	/** UI-owned content identifier; may identify training or any other popup content. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Popup Action")
	FName PopupId;
};

/** Scalar-only identity shared by every new Objective Action. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	ETerObjectiveLayer Layer = ETerObjectiveLayer::Main;
};

/** None waits for the whole objective; a key waits for that sub-objective. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventObjectiveSubPayload : public FTerEventObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FName SubObjectiveKey;
};
