#pragma once

#include "CoreMinimal.h"
#include "TerInteractionTypes.generated.h"

class AActor;
class UAnimMontage;
class UTerInteractionAction;

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionOption
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<UTerInteractionAction> Action;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText Prompt;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 Priority = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	float HoldDuration = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FName StableId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionPromptEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText Prompt;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	float HoldDuration = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	bool bSelected = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionPromptMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TArray<FTerInteractionPromptEntry> Entries;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 SelectedIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 WindowOffset = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 TotalOptionCount = 0;
};
