#pragma once

#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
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

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	ETerAttackType AttackType = ETerAttackType::Weak;
};

/** An animation asks the character to put its Action weapon away now, before its action ends. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerWeaponStowMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<AActor> Character = nullptr;
};
