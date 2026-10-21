#pragma once

#include "Engine/DataAsset.h"
#include "TerAttackChargeData.generated.h"

class UTerAttackMotionData;
class UTerChargeMotionData;

UCLASS(BlueprintType)
class TERGAME_API UTerAttackChargeData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge", meta=(ClampMin="0.01"))
	float ChargeDuration = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge")
	TObjectPtr<UTerChargeMotionData> ChargeMotion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge")
	TObjectPtr<UTerAttackMotionData> ChargeAttack;
};
