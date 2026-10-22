#pragma once

#include "StructUtils/InstancedStruct.h"
#include "TerItemRuntimeState.generated.h"

/** Base for item-owned, persistent state. Concrete states carry named, typed values. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerItemRuntimeState
{
	GENERATED_BODY()
};
