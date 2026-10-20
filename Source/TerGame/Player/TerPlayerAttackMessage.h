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

/** An animation asks the character to put its Action weapon away now, before its action ends. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerWeaponStowMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<AActor> Character = nullptr;
};
