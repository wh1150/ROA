#pragma once

#include "Engine/DataTable.h"
#include "TerAttackFollowUpTableRow.generated.h"

class UTerAttackFollowUpData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackFollowUpTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Follow Up")
	TObjectPtr<UTerAttackFollowUpData> DataAsset = nullptr;
};
