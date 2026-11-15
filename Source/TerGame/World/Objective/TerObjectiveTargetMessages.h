#pragma once

#include "World/Objective/TerObjectiveSignal.h"
#include "TerObjectiveTargetMessages.generated.h"

class APawn;
class UWorld;

/** IDs are copied before interaction callbacks can destroy or unload their target. */
USTRUCT()
struct FTerObjectiveTargetSignalMessage
{
	GENERATED_BODY()

	UPROPERTY()
	FName TargetId;

	UPROPERTY()
	ETerObjectiveSignalSource Source = ETerObjectiveSignalSource::TargetReached;

	UPROPERTY()
	TObjectPtr<APawn> PlayerPawn = nullptr;

	UPROPERTY()
	TObjectPtr<UWorld> World = nullptr;
};
