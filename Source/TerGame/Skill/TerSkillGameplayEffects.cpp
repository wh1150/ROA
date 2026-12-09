#include "Skill/TerSkillGameplayEffects.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Skill/TerSkillTags.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSkillGameplayEffects)

bool UTerSkillGameplayEffect::CollectSetByCallerTags(const UGameplayEffect& Effect, FGameplayTagContainer& OutTags, FString& OutError)
{
	OutTags.Reset();
	OutError.Reset();
	const auto Collect = [&OutTags, &OutError](const FGameplayEffectModifierMagnitude& Magnitude)
	{
		if (Magnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller) return true;
		const FSetByCallerFloat& Input = Magnitude.GetSetByCallerFloat();
		if (!Input.DataTag.IsValid())
		{
			OutError = TEXT("Skill effects require tag-based SetByCaller inputs; name-based inputs are unsupported.");
			return false;
		}
		OutTags.AddTag(Input.DataTag);
		return true;
	};
	for (const FGameplayModifierInfo& Modifier : Effect.Modifiers)
	{
		if (!Collect(Modifier.ModifierMagnitude)) return false;
	}
	for (const FGameplayEffectExecutionDefinition& Execution : Effect.Executions)
	{
		for (const FGameplayEffectExecutionScopedModifierInfo& Modifier : Execution.CalculationModifiers)
		{
			if (!Collect(Modifier.ModifierMagnitude)) return false;
		}
	}
	return true;
}

bool UTerSkillGameplayEffect::GetParameterOrder(TSubclassOf<UGameplayEffect> EffectClass, TArray<FGameplayTag>& OutOrder, FString& OutError)
{
	OutOrder.Reset();
	OutError.Reset();
	const UGameplayEffect* Effect = EffectClass ? EffectClass.GetDefaultObject() : nullptr;
	if (!Effect)
	{
		OutError = TEXT("An effect class is required.");
		return false;
	}
	if (const auto* SkillEffect = Cast<UTerSkillGameplayEffect>(Effect))
	{
		if (!SkillEffect->ValidateParameterOrder(OutError)) return false;
		OutOrder = SkillEffect->ParameterOrder;
		return true;
	}
	// 일반 효과는 입력 순서가 정의되어 있지 않으므로 입력이 없는 경우에만 허용한다.
	FGameplayTagContainer Inputs;
	if (!CollectSetByCallerTags(*Effect, Inputs, OutError)) return false;
	if (!Inputs.IsEmpty())
	{
		OutError = FString::Printf(TEXT("%s uses SetByCaller inputs; derive it from UTerSkillGameplayEffect and set ParameterOrder."),
			*EffectClass->GetName());
		return false;
	}
	return true;
}

bool UTerSkillGameplayEffect::ValidateParameterOrder(FString& OutError) const
{
	FGameplayTagContainer Inputs;
	if (!CollectSetByCallerTags(*this, Inputs, OutError)) return false;
	TSet<FGameplayTag> Ordered;
	for (const FGameplayTag& Tag : ParameterOrder)
	{
		bool bAlreadyListed = false;
		Ordered.Add(Tag, &bAlreadyListed);
		if (!Tag.IsValid() || bAlreadyListed || !Inputs.HasTagExact(Tag))
		{
			OutError = FString::Printf(TEXT("%s: ParameterOrder entry '%s' is empty, duplicated, or not used by a SetByCaller modifier."),
				*GetClass()->GetName(), *Tag.ToString());
			return false;
		}
	}
	if (Ordered.Num() != Inputs.Num())
	{
		OutError = FString::Printf(TEXT("%s: ParameterOrder must list every SetByCaller input (%s)."),
			*GetClass()->GetName(), *Inputs.ToStringSimple());
		return false;
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerSkillGameplayEffect::IsDataValid(FDataValidationContext& Context) const
{
	// 에디터 상태 문구에 검증 결과가 반영되도록 UGameplayEffect의 요구에 따라 파생 클래스 검증을 Super보다 먼저 실행한다.
	FString Error;
	const bool bOrderValid = ValidateParameterOrder(Error);
	if (!bOrderValid)
	{
		Context.AddError(FText::FromString(Error));
	}
	const EDataValidationResult Result = Super::IsDataValid(Context);
	return bOrderValid ? Result : EDataValidationResult::Invalid;
}
#endif

UTerGameplayEffect_SkillDashCharge::UTerGameplayEffect_SkillDashCharge()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillJustDodgeBulletTime::UTerGameplayEffect_SkillJustDodgeBulletTime()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetJustDodgeBulletTimeAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillPerfectGuardDuration::UTerGameplayEffect_SkillPerfectGuardDuration()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetPerfectGuardDurationBonusPercentAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillShieldRecoveryRate::UTerGameplayEffect_SkillShieldRecoveryRate()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetRegenerativeArmorRecoveryRateBonusPercentAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillMaxPower::UTerGameplayEffect_SkillMaxPower()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetMaxPowerAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillShieldFirstRecovery::UTerGameplayEffect_SkillShieldFirstRecovery()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetRegenerativeArmorFirstRecoveryBonusPercentAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillMaxShield::UTerGameplayEffect_SkillMaxShield()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillMaxHealth::UTerGameplayEffect_SkillMaxHealth()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerCharacterAttributeSet::GetMaxHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillAttackPower::UTerGameplayEffect_SkillAttackPower()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetAttackPowerAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillBurstDamage::UTerGameplayEffect_SkillBurstDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetBurstDamageBonusPercentAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillPotionCharge::UTerGameplayEffect_SkillPotionCharge()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetPotionMaxChargesBonusAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillPotionHeal::UTerGameplayEffect_SkillPotionHeal()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetPotionHealBonusAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillDashDistance::UTerGameplayEffect_SkillDashDistance()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute();
	Modifier.ModifierOp = EGameplayModOp::Multiplicitive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillDashRechargeTime::UTerGameplayEffect_SkillDashRechargeTime()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetDashRechargeTimeReductionAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillKillShieldRecovery::UTerGameplayEffect_SkillKillShieldRecovery()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetKillShieldRecoveryAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillImpactPower::UTerGameplayEffect_SkillImpactPower()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetImpactPowerAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TerSkillTags::Data_Value;
	Modifier.ModifierMagnitude = Magnitude;
	ParameterOrder = {TerSkillTags::Data_Value};
}

UTerGameplayEffect_SkillUnlock::UTerGameplayEffect_SkillUnlock()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}
