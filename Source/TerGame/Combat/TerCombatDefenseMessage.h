#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "TerCombatDefenseMessage.generated.h"

class AActor;

/**
 * Broadcast on TerCombatGameplayTags::Message_Defense through UGameplayMessageSubsystem
 * whenever a hit resolves as Perfect Guard, Guarded, or Guard Broken.
 * Presentation (camera, hit stop, sound) listens here instead of the combat flow.
 */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCombatDefenseMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	TObjectPtr<AActor> Defender = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	TObjectPtr<AActor> Attacker = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	ETerDamageDefenseResult DefenseResult = ETerDamageDefenseResult::None;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	FVector AttackDirection = FVector::ZeroVector;
};
