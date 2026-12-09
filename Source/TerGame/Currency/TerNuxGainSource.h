#pragma once

#include "CoreMinimal.h"
#include "TerNuxGainSource.generated.h"

UENUM(BlueprintType)
enum class ETerNuxGainPresentation : uint8
{
	Absorb,
	BurstOnly
};

struct FTerNuxGainSource
{
	FVector SourceLocation = FVector::ZeroVector;
	ETerNuxGainPresentation Presentation = ETerNuxGainPresentation::BurstOnly;
};
