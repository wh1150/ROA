#pragma once

#include "GameplayEffectExecutionCalculation.h"
#include "AttributeSet.h"
#include "TerExecCalc_Damage.generated.h"

class UAbilitySystemComponent;

/** Exact target tag to source attribute mapping; content may add rules without rank-specific branches. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerTargetTagDamageBonusRule
{
	GENERATED_BODY()

	FTerTargetTagDamageBonusRule() = default;
	FTerTargetTagDamageBonusRule(FGameplayTag InTargetTag, FGameplayAttribute InBonusAttribute)
		: TargetTag(InTargetTag), BonusAttribute(InBonusAttribute) {}

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Damage")
	FGameplayTag TargetTag;

	/** Fractional bonus on the source ASC. The corresponding AttributeSet must be registered there. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Damage")
	FGameplayAttribute BonusAttribute;
};

/** Shared pre-defense damage execution, with separate player and monster calculation paths. */
UCLASS(Blueprintable)
class TERGAME_API UTerExecCalc_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UTerExecCalc_Damage();

	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;

protected:
	/** Matching rules add together. Blueprint subclasses may map content-defined tags and AttributeSets. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Damage")
	TArray<FTerTargetTagDamageBonusRule> TargetTagDamageBonuses;

private:
	float CalculatePlayerDamage(const UAbilitySystemComponent& SourceAbilitySystem, const FGameplayEffectSpec& Spec) const;
	float CalculateMonsterDamage(const FGameplayEffectSpec& Spec) const;
	float CalculateTargetTagDamageBonus(const UAbilitySystemComponent& SourceAbilitySystem, const FGameplayEffectSpec& Spec) const;
};
