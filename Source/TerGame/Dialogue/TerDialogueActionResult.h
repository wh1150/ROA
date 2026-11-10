#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "TerDialogueActionResult.generated.h"

UENUM(BlueprintType)
enum class ETerDialogueActionStatus : uint8 { Completed, Skipped, Cancelled, Failed, TimedOut };

UENUM(BlueprintType)
enum class ETerDialogueResultComparison : uint8 { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual, Exists, NotExists };

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueActionCompletion
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid SessionId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid RequestId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETerDialogueActionStatus Status = ETerDialogueActionStatus::Completed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGameplayTag OutcomeTag;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PayloadVersion = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FInstancedStruct Payload;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Error;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid SkipRequestId;
};

/** Checkpoint-safe value: no receiver, runner or live request references. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueStoredActionResult
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadOnly) FGameplayTag ActionTag;
	UPROPERTY(SaveGame, BlueprintReadOnly) ETerDialogueActionStatus Status = ETerDialogueActionStatus::Completed;
	UPROPERTY(SaveGame, BlueprintReadOnly) FGameplayTag OutcomeTag;
	UPROPERTY(SaveGame, BlueprintReadOnly) int32 PayloadVersion = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly) FInstancedStruct Payload;
	bool Serialize(FArchive& Ar);
};

template<> struct TStructOpsTypeTraits<FTerDialogueStoredActionResult> : TStructOpsTypeTraitsBase2<FTerDialogueStoredActionResult>
{ enum { WithSerializer = true }; };

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueResultPredicate
{
	GENERATED_BODY()
	/** Local key or exported LaneNodeId.Key / SubDialogue output key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetActionResultKeys")) FName ResultKey;
	/** Required for explicitly exported sub-dialogue results; local keys infer it from their Action. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(Categories="Ter.Dialogue"))
	FGameplayTag ActionTag;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetActionResultFields")) FName Field = TEXT("OutcomeTag");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETerDialogueResultComparison Comparison = ETerDialogueResultComparison::Equal;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Value;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) double Tolerance = 0.0001;
};

namespace TerDialogueActionResults
{
	TERGAME_API bool Validate(FGameplayTag ActionTag, const FTerDialogueStoredActionResult& Result, FText& Error);
	TERGAME_API bool ValidatePredicate(FGameplayTag ActionTag, const FTerDialogueResultPredicate& Predicate, FText& Error);
	TERGAME_API bool Matches(const FTerDialogueStoredActionResult* Result, const FTerDialogueResultPredicate& Predicate);
	TERGAME_API TArray<FString> GetFields(FGameplayTag ActionTag);
	TERGAME_API bool ImportPredicate(const TSharedPtr<FJsonObject>& Json, FTerDialogueResultPredicate& Predicate, FString& Error);
	TERGAME_API TSharedPtr<FJsonObject> ExportPredicate(const FTerDialogueResultPredicate& Predicate);
}
