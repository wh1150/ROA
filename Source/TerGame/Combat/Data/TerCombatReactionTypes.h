#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerCombatReactionTypes.generated.h"

class AActor;
class UAnimMontage;

/** Immutable gameplay rules; presentation remains on the receiver. Add new stages here in C++. */
struct TERGAME_API FTerCombatReactionStageDefinition
{
	FGameplayTag Tag;
	int32 Order;
	bool bCanCancelWithGuard;
	bool bCanCancelWithDash;
	bool bBlocksJump;
};

namespace TerCombatReactionStages
{
	TERGAME_API const FTerCombatReactionStageDefinition* FindDefinition(FGameplayTag Stage);
	/** Unspecified or unsupported attack stages resolve to Light. Explicit Reaction.None is preserved. */
	TERGAME_API FGameplayTag NormalizeAttackStage(FGameplayTag Stage);
	/** Maps an attack-side variant (e.g. Falldown.GuardKnockback) to its base stage; other stages are returned unchanged. */
	TERGAME_API FGameplayTag GetBaseStage(FGameplayTag Stage);
	/** Only centrally defined stages override the attack default; otherwise preserve DefaultStage unchanged. */
	TERGAME_API FGameplayTag ResolveOverride(FGameplayTag OverrideStage, FGameplayTag DefaultStage);
	TERGAME_API FGameplayTag GetLowerStage(FGameplayTag Stage);
}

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
