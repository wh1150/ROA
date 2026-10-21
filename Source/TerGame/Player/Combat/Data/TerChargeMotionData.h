#pragma once

#include "Engine/DataAsset.h"
#include "TerChargeMotionData.generated.h"

class UAnimMontage;

UCLASS(BlueprintType)
class TERGAME_API UTerChargeMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge")
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge")
	TObjectPtr<UAnimMontage> StartMotion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge")
	TObjectPtr<UAnimMontage> LoopMotion;
};
