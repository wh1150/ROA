#pragma once

#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerUIMessages.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIAttackStackMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	TArray<ETerAttackInput> Inputs;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIEmptyMessage
{
	GENERATED_BODY()
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIBurstProgressMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	float Progress = 0.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIBurstEndedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	bool bBurstExecuted = false;
};
