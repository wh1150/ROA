#pragma once

#include "CoreMinimal.h"
#include "TerWorldResetTypes.generated.h"

class UWorld;

UENUM(BlueprintType)
enum class ETerWorldResetReason : uint8
{
	Rest,
	Respawn,
	Load,
	FastTravel
};

/** GameplayMessage is GameInstance-scoped; listeners must filter by World. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerWorldResetMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Reset")
	TObjectPtr<UWorld> World = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Reset")
	ETerWorldResetReason Reason = ETerWorldResetReason::Rest;
};
