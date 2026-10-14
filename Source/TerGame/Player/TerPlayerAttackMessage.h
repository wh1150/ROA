#pragma once

#include "GameplayTagContainer.h"
#include "TerPlayerAttackMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerAttackStartedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<AActor> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	FGameplayTag AttackTag;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerAttackTimingMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<AActor> Character = nullptr;
};
