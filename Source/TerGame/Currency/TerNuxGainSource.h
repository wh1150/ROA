#pragma once

#include "CoreMinimal.h"
#include "TerNuxGainSource.generated.h"

class AActor;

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
	/** Set only for kill rewards; lets presentation wait for the body's death explosion. */
	TWeakObjectPtr<AActor> DeathSource;
};
