#pragma once

#include "CoreMinimal.h"
#include "TerAcquisitionBannerTypes.generated.h"

UENUM(BlueprintType)
enum class ETerAcquisitionBannerKind : uint8
{
	Major,
	Minor
};

UENUM(BlueprintType)
enum class ETerAcquisitionBannerOverride : uint8
{
	UseCategoryRule,
	Major,
	Minor
};
