#pragma once

#include "Engine/DataTable.h"
#include "TerChargeMotionTableRow.generated.h"

class UTerChargeMotionData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerChargeMotionTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge Motion")
	TObjectPtr<UTerChargeMotionData> DataAsset = nullptr;
};
