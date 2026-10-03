#pragma once

#include "GameplayTagContainer.h"
#include "TerPlayerActionStateMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerActionStateMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Action")
	TObjectPtr<AActor> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Action")
	FGameplayTag PreviousState;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Action")
	FGameplayTag State;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Action")
	FGameplayTagContainer PreviousWindows;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Action")
	FGameplayTagContainer Windows;
};
