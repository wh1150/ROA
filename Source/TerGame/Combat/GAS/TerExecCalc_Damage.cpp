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
}

void UTerExecCalc_Damage::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const float FixedDamage = TerExecCalcDamagePrivate::ReadNonNegativeSetByCaller(
		Spec, TerCombatGameplayTags::Data_Damage_Fixed);
	const float AttackPowerMultiplier = TerExecCalcDamagePrivate::ReadNonNegativeSetByCaller(
		Spec, TerCombatGameplayTags::Data_Damage_AttackPowerMultiplier);

	float AttackPower = 0.0f;
	if (AttackPowerMultiplier > 0.0f)
	{
		const UAbilitySystemComponent* SourceAbilitySystem = ExecutionParams.GetSourceAbilitySystemComponent();
		if (SourceAbilitySystem && SourceAbilitySystem->HasAttributeSetForAttribute(
			UTerPlayerAttributeSet::GetAttackPowerAttribute()))
		{
			AttackPower = SourceAbilitySystem->GetNumericAttribute(
				UTerPlayerAttributeSet::GetAttackPowerAttribute());
			AttackPower = FMath::IsFinite(AttackPower) ? FMath::Max(0.0f, AttackPower) : 0.0f;
		}
	}

	const float IncomingDamage = FMath::Max(0.0f, FixedDamage + AttackPower * AttackPowerMultiplier);
	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
		UTerCharacterAttributeSet::GetIncomingDamageAttribute(),
		EGameplayModOp::Additive,
		IncomingDamage));
}
