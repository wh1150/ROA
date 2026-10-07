#pragma once

#include "CoreMinimal.h"
#include "TerDialogueUITestPayload.generated.h"

/** Example Action schema: editable UPROPERTY names are the JSON payload field names. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueUITestLightPayload
{
	GENERATED_BODY()
	/** Receiver-local target alias; not an asset path or an arbitrary actor lookup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") FName TargetKey = TEXT("Light");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action", meta=(ClampMin="0.0")) float TargetIntensity = 18000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action", meta=(ClampMin="0.01")) float Duration = 1.f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueUITestQTEPayload
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 RequiredSuccesses = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Duration = 8.f;
};
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueUITestQTEResult
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Score = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SuccessCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FailureCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ElapsedSeconds = 0.f;
};
