#pragma once

#include "CoreTypes.h"
#include "TerItemGrade.generated.h"

UENUM(BlueprintType)
enum class ETerItemGrade : uint8
{
	Common,
	Uncommon,
	Rare,
	Unique,
	Legendary,
	Set
};
