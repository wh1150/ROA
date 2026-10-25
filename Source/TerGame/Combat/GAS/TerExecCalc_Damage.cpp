#include "Combat/GAS/TerExecCalc_Damage.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"

namespace TerExecCalcDamagePrivate
{
	float ReadNonNegativeSetByCaller(const FGameplayEffectSpec& Spec, const FGameplayTag& Tag)
	{
		const float Value = Spec.GetSetByCallerMagnitude(Tag, false, 0.0f);
		return FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 0.0f;
	}
}

UTerExecCalc_Damage::UTerExecCalc_Damage()
{
	TargetTagDamageBonuses = {
		{TerCombatGameplayTags::Character_Type_Enemy_Normal, UTerPlayerAttributeSet::GetNormalTargetDamageBonusAttribute()},
		{TerCombatGameplayTags::Character_Type_Enemy_Elite, UTerPlayerAttributeSet::GetEliteTargetDamageBonusAttribute()},
		{TerCombatGameplayTags::Character_Type_Enemy_Boss, UTerPlayerAttributeSet::GetBossTargetDamageBonusAttribute()}
	};
}

void UTerExecCalc_Damage::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const UAbilitySystemComponent* SourceAbilitySystem = ExecutionParams.GetSourceAbilitySystemComponent();
	const bool bPlayerSource = SourceAbilitySystem && SourceAbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetAttackPowerAttribute());
	const float IncomingDamage = bPlayerSource ? CalculatePlayerDamage(*SourceAbilitySystem, Spec) : CalculateMonsterDamage(Spec);
	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
		UTerCharacterAttributeSet::GetIncomingDamageAttribute(),
		EGameplayModOp::Additive,
		IncomingDamage));
}

float UTerExecCalc_Damage::CalculatePlayerDamage(
	const UAbilitySystemComponent& SourceAbilitySystem, const FGameplayEffectSpec& Spec) const
{
	const float AttackPowerMultiplier = TerExecCalcDamagePrivate::ReadNonNegativeSetByCaller(
		Spec, TerCombatGameplayTags::Data_Damage_AttackPowerMultiplier);

	float AttackPower = 0.0f;
	if (AttackPowerMultiplier > 0.0f)
	{
		AttackPower = SourceAbilitySystem.GetNumericAttribute(UTerPlayerAttributeSet::GetAttackPowerAttribute());
		AttackPower = FMath::IsFinite(AttackPower) ? FMath::Max(0.0f, AttackPower) : 0.0f;
	}

	const float FixedDamage = TerExecCalcDamagePrivate::ReadNonNegativeSetByCaller(Spec, TerCombatGameplayTags::Data_Damage_Fixed);
	return FMath::Max(0.0f, FixedDamage + AttackPower * AttackPowerMultiplier)
		* (1.0f + CalculateTargetTagDamageBonus(SourceAbilitySystem, Spec));
}

float UTerExecCalc_Damage::CalculateMonsterDamage(const FGameplayEffectSpec& Spec) const
{
	// Monster attacks supply their authored damage directly; they do not use player AttackPower or gear bonuses.
	return TerExecCalcDamagePrivate::ReadNonNegativeSetByCaller(Spec, TerCombatGameplayTags::Data_Damage_Fixed);
}

float UTerExecCalc_Damage::CalculateTargetTagDamageBonus(
	const UAbilitySystemComponent& SourceAbilitySystem, const FGameplayEffectSpec& Spec) const
{
	const FGameplayTagContainer* TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();
	float Bonus = 0.0f;
	if (TargetTags)
	{
		for (const FTerTargetTagDamageBonusRule& Rule : TargetTagDamageBonuses)
		{
			if (Rule.TargetTag.IsValid() && TargetTags->HasTagExact(Rule.TargetTag)
				&& Rule.BonusAttribute.IsValid() && SourceAbilitySystem.HasAttributeSetForAttribute(Rule.BonusAttribute))
			{
				const float Value = SourceAbilitySystem.GetNumericAttribute(Rule.BonusAttribute);
				Bonus += FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 0.0f;
			}
		}
	}
	return Bonus;
}
