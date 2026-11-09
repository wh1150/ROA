#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
#include "TerDialogueActionPayload.generated.h"

class FJsonObject;

/** Starter schema usable in Project Settings; receivers interpret TargetKey through their context. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueMovePayload
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") FName TargetKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") FVector Offset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action", meta=(ClampMin="0.0")) float Duration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") bool bRelative = true;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueActionSchema
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Action", meta=(Categories="Ter.Dialogue"))
	FGameplayTag ActionTag;
	UPROPERTY(EditAnywhere, Category="Action", meta=(ClampMin="1")) int32 Version = 1;
	/** Choose a USTRUCT in the picker; its editable fields become the action's named parameters. */
	UPROPERTY(EditAnywhere, Category="Action") FInstancedStruct DefaultPayload;
	UPROPERTY(EditAnywhere, Category="Result") int32 ResultVersion = 1;
	UPROPERTY(EditAnywhere, Category="Result") FInstancedStruct DefaultResultPayload;
	UPROPERTY(EditAnywhere, Category="Result", meta=(Categories="Ter")) FGameplayTagContainer AllowedOutcomes;
	UPROPERTY(EditAnywhere, Category="Skip") bool bAllowSkip = false;
	/** QTE input is owned by its receiver; normal advance/click must not also skip it. */
	UPROPERTY(EditAnywhere, Category="Skip") bool bConsumesAdvanceInput = false;
};

namespace TerDialogueActionPayload
{
	TERGAME_API bool ValidateValue(const FInstancedStruct& Payload, FText& Error);
	TERGAME_API bool Import(FGameplayTag Tag, int32 Version, const TSharedPtr<FJsonObject>& Json, FInstancedStruct& OutPayload, FText& Error);
	TERGAME_API bool Export(FGameplayTag Tag, int32 Version, const FInstancedStruct& Payload, TSharedPtr<FJsonObject>& OutJson, FText& Error);
	TERGAME_API bool Validate(FGameplayTag Tag, int32 Version, const FInstancedStruct& Payload, FText& Error);
}
