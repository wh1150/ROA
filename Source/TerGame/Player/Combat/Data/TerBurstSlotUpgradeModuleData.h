#pragma once

#include "Engine/DataAsset.h"
#include "TerBurstSlotUpgradeModuleData.generated.h"

UCLASS(BlueprintType, meta=(DisplayName="Burst Slot Upgrade Module"))
class TERGAME_API UTerBurstSlotUpgradeModuleData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module")
	FText Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module")
	FText Description;
};
