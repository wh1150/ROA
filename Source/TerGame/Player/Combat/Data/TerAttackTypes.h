#pragma once

#include "CoreMinimal.h"
#include "TerAttackTypes.generated.h"

UENUM(BlueprintType)
enum class ETerAttackInput : uint8
{
	Weak,
	Strong
};

UENUM(BlueprintType)
enum class ETerAttackType : uint8
{
	Weak,
	Strong,
	Burst
};

UENUM(BlueprintType)
enum class ETerBurstType : uint8
{
	Normal,
	FollowUp UMETA(DisplayName="Follow Up"),
	Charge
};
