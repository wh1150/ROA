#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "TerSwordWaveTypes.generated.h"

namespace TerSwordWaveTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Slash_Small);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Slash_Medium);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Slash_Large);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Thrust_Small);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Thrust_Medium);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Thrust_Large);
}

// Retained to deserialize the selection stored in existing montage notifies.
UENUM(BlueprintType)
enum class ETerSwordWaveStrength : uint8
{
	Small,
	Medium,
	Large
};
