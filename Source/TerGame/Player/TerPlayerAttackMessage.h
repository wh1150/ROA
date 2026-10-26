#pragma once

#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerAttackMessage.generated.h"

class AActor;
class UTerBurstSlotUpgradeModuleData;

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

	/** The module equipped on the started Burst's slot; empty for non-Burst attacks or an empty slot. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	TObjectPtr<UTerBurstSlotUpgradeModuleData> BurstSlotUpgradeModule = nullptr;

	/** INDEX_NONE for the attack's own motion; 0 and up for the Burst's follow-up attacks in order. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Attack")
	int32 FollowUpIndex = INDEX_NONE;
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
