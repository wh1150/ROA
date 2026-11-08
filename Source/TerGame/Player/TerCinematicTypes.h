#pragma once

#include "CoreMinimal.h"
#include "TerCinematicTypes.generated.h"

class APlayerController;

/** Local presentation state. The HUD may request a snapshot after it starts listening. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCinematicSkipState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<APlayerController> Player;

	UPROPERTY(BlueprintReadOnly)
	FGuid SessionId;

	UPROPERTY(BlueprintReadOnly)
	FGuid RequestId;

	UPROPERTY(BlueprintReadOnly)
	bool bActive = false;

	UPROPERTY(BlueprintReadOnly)
	bool bShowPrompt = false;

	UPROPERTY(BlueprintReadOnly)
	bool bCanSkip = false;

	UPROPERTY(BlueprintReadOnly)
	float HoldProgress = 0.0f;

	UPROPERTY(BlueprintReadOnly)
	float HoldDuration = 3.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCinematicSkipStateRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<APlayerController> Player;
};

DECLARE_DELEGATE_RetVal(bool, FTerCanSkipCinematic);
DECLARE_DELEGATE_RetVal(bool, FTerRequestCinematicSkip);
