#pragma once

#include "Engine/DataAsset.h"
#include "TerSmearEffectPreset.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UTerSmearEffectPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", Units="cm"))
	float MaxDistanceFromBone = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Density = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Midpoint = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float PullAngle = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SpikeVariation = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0"))
	float CatchupSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", Units="s"))
	float FadeOutDuration = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float BoneToSmearMaxAngle = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Effect", meta=(ClampMin="0.0"))
	float AngleCatchupSpeed = 1000.0f;
};
