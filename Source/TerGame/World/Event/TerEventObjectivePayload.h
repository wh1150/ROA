#pragma once

#include "CoreMinimal.h"
#include "TerEventObjectivePayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventIssueObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bResetProgress = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventCheckObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bWait = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventCompleteObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ObjectiveId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventResetObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ObjectiveId;
};
