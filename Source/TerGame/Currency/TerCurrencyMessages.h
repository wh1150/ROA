#pragma once

#include "Currency/TerNuxGainSource.h"
#include "TerCurrencyMessages.generated.h"

class ATerPlayerState;

USTRUCT(BlueprintType)
struct TERGAME_API FTerNuxGainedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Currency|Message")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Currency|Message")
	int32 Amount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Currency|Message")
	FVector SourceLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Currency|Message")
	ETerNuxGainPresentation Presentation = ETerNuxGainPresentation::BurstOnly;
};
