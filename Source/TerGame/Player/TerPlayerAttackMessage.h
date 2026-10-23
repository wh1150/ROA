#pragma once

#include "GameplayTagContainer.h"
#include "TerPlayerAttackMessage.generated.h"

class AActor;
class UTerCooperativeAttackPattern;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerAttackStartedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<AActor> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	FGameplayTag AttackTag;

	/** The started motion's cooperative attack, if it has one. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<UTerCooperativeAttackPattern> CooperativePattern = nullptr;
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
