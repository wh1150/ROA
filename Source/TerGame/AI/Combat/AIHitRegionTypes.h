#pragma once

#include "CoreMinimal.h"
#include "AIHitRegionTypes.generated.h"

UENUM(BlueprintType)
enum class EAIHitRegion : uint8
{
	Unknown,
	Body,
	Head,
	LeftArm,
	RightArm,
	LeftLeg,
	RightLeg
};
