#pragma once

#include "CoreMinimal.h"
#include "TerCombatReactionTypes.generated.h"

class AActor;
class UAnimMontage;

/** Directional animation choices for one reaction. Direction names describe where the attacker is relative to the target. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCombatReactionMontages
{
	GENERATED_BODY()

	UAnimMontage* Resolve(const AActor* Target, const FVector& AttackDirection) const;
	/** A reaction set is usable only when Fallback is configured; directional Montages are optional overrides. */
	bool HasAnyMontage() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Fallback;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Front;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Back;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Left;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Right;
};
