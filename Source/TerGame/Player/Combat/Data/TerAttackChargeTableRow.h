#pragma once

#include "Engine/DataTable.h"
#include "TerAttackChargeTableRow.generated.h"

class UTerAttackChargeData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackChargeTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge")
	TObjectPtr<UTerAttackChargeData> DataAsset = nullptr;
};
