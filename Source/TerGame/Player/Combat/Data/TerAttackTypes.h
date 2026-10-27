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

/** Per-hit override of whether the attack requests hit stop. */
UENUM(BlueprintType)
enum class ETerHitStopOverride : uint8
{
	UseAttack UMETA(DisplayName="Use Attack Setting"),
	On,
	Off
};

namespace TerHitStop
{
	inline bool Resolve(const ETerHitStopOverride Override, const bool bAttackSetting)
	{
		return Override == ETerHitStopOverride::UseAttack ? bAttackSetting : Override == ETerHitStopOverride::On;
	}
}

UENUM(BlueprintType)
enum class ETerBurstType : uint8
{
	Normal,
	FollowUp UMETA(DisplayName="Follow Up"),
	Charge
};
