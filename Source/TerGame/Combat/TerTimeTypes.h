#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "TerTimeTypes.generated.h"

UENUM(BlueprintType)
enum class ETerTimeBasis : uint8
{
	World,
	Player,
	Real
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerTimeValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Time", meta=(ClampMin="0", Units="s"))
	float Seconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Time")
	ETerTimeBasis Basis = ETerTimeBasis::World;
};

