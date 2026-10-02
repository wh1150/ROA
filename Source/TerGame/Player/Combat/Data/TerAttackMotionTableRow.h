#pragma once

#include "Engine/DataTable.h"
#include "TerAttackMotionTableRow.generated.h"

class UTerAttackMotionData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackMotionTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	TObjectPtr<UTerAttackMotionData> DataAsset = nullptr;
};
