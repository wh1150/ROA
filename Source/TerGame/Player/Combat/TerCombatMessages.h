#pragma once

#include "CoreMinimal.h"
#include "TerCombatMessages.generated.h"

class AActor;

/**
 * Broadcast on TerPlayerTags::Message_CombatState through UGameplayMessageSubsystem
 * when an actor enters or leaves combat.
 */
USTRUCT(BlueprintType)
struct FTerCombatStateMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Combat")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Combat")
	bool bInCombat = false;
};

/** Current combat opponents of a player. Broadcast when the list changes. */
USTRUCT()
struct FTerCombatOpponentsMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Opponents;
};
