#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "TerAcquisitionBannerSettings.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UTerAcquisitionBannerSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerAcquisitionBannerSettings();

	UPROPERTY(EditAnywhere, Category="Acquisition Banner", meta=(Categories="Ter.Item.Category"))
	TMap<FGameplayTag, ETerAcquisitionBannerKind> CategoryRules;

	UPROPERTY(EditAnywhere, Category="Acquisition Banner", meta=(ClampMin="1"))
	int32 MaxMinorEntries = 4;

	UPROPERTY(EditAnywhere, Category="Acquisition Banner", meta=(ClampMin="0.01", Units="s"))
	float MajorDisplaySeconds = 3.0f;

	UPROPERTY(EditAnywhere, Category="Acquisition Banner", meta=(ClampMin="0.01", Units="s"))
	float MinorDisplaySeconds = 4.0f;
};
