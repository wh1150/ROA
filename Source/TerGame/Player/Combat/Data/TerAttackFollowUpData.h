#pragma once

#include "Engine/DataAsset.h"
#include "TerAttackFollowUpData.generated.h"

class UTerAttackMotionData;

UCLASS(BlueprintType)
class TERGAME_API UTerAttackFollowUpData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow Up")
	TArray<TObjectPtr<UTerAttackMotionData>> FollowUpList;
};
