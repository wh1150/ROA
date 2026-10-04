#pragma once

#include "Engine/DataAsset.h"
#include "TerSmearTargetPreset.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UTerSmearTargetPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Target")
	TArray<FName> DynamicSmearsComponentTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Target")
	TArray<FName> TrackedBones;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear|Target")
	TArray<FName> NegatingBones;
};
