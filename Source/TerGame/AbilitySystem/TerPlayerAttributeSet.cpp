#include "AbilitySystem/TerPlayerAttributeSet.h"

UTerPlayerAttributeSet::UTerPlayerAttributeSet()
{
	InitMaxPower(100.0f);
	InitAttackPower(300.0f);
	InitAttackSpeedMultiplier(1.0f);
	InitImpactPower(30.0f);
	InitMaxRegenerativeArmor(50.0f);
	InitRegenerativeArmor(50.0f);
	InitRegenerativeArmorRecoveryRateBonusPercent(0.0f);
	InitRegenerativeArmorFirstRecoveryBonusPercent(0.0f);
	InitDashMaxChargesBonus(0.0f);
	InitDashDistanceMultiplier(1.0f);
	InitJustDodgeBulletTime(0.0f);
	InitPerfectGuardDurationBonus(0.0f);
	InitPerfectGuardDurationBonusPercent(0.0f);
	InitNormalTargetDamageBonus(0.0f);
	InitEliteTargetDamageBonus(0.0f);
	InitBossTargetDamageBonus(0.0f);
	InitBurstDamageBonusPercent(0.0f);
	InitPotionMaxChargesBonus(0.0f);
	InitDashRechargeTimeReduction(0.0f);
	InitPotionHealBonus(0.0f);
	InitKillShieldRecovery(0.0f);
}

void UTerPlayerAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampGearAttribute(Attribute, NewValue);
}

void UTerPlayerAttributeSet::ClampGearAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetAttackSpeedMultiplierAttribute())
	{
		NewValue = FMath::IsFinite(NewValue) ? FMath::Clamp(NewValue, 0.5f, 2.0f) : 1.0f;
		return;
	}
	float Minimum = 0.0f;
	float Maximum;
	float DefaultValue = 0.0f;
	if (Attribute == GetDashMaxChargesBonusAttribute() || Attribute == GetPotionMaxChargesBonusAttribute())
	{
		Maximum = 100.0f;
	}
	else if (Attribute == GetDashDistanceMultiplierAttribute())
	{
		Minimum = 0.1f;
		Maximum = 3.0f;
		DefaultValue = 1.0f;
	}
	else if (Attribute == GetDashRechargeTimeReductionAttribute())
	{
		Maximum = 100.0f;
	}
	else if (Attribute == GetPotionHealBonusAttribute() || Attribute == GetKillShieldRecoveryAttribute())
	{
		Maximum = 10000.0f;
	}
	else if (Attribute == GetPerfectGuardDurationBonusAttribute())
	{
		Maximum = 1.0f;
	}
	else if (Attribute == GetJustDodgeBulletTimeAttribute())
	{
		Maximum = 30.0f;
	}
	else if (Attribute == GetRegenerativeArmorFirstRecoveryBonusPercentAttribute())
	{
		Maximum = 100.0f;
	}
	else if (Attribute == GetRegenerativeArmorRecoveryRateBonusPercentAttribute()
		|| Attribute == GetPerfectGuardDurationBonusPercentAttribute() || Attribute == GetBurstDamageBonusPercentAttribute())
	{
		Maximum = 1000.0f;
	}
	else if (Attribute == GetNormalTargetDamageBonusAttribute() || Attribute == GetEliteTargetDamageBonusAttribute()
		|| Attribute == GetBossTargetDamageBonusAttribute())
	{
		Maximum = 10.0f;
	}
	else
	{
		return;
	}
	NewValue = FMath::IsFinite(NewValue) ? FMath::Clamp(NewValue, Minimum, Maximum) : DefaultValue;
}

void UTerPlayerAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampGearAttribute(Attribute, NewValue);
	if (Attribute == GetRegenerativeArmorAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxRegenerativeArmor());
	}
	else if (Attribute == GetMaxRegenerativeArmorAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
	else if (Attribute == GetAttackPowerAttribute() || Attribute == GetImpactPowerAttribute() || Attribute == GetMaxPowerAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
}

void UTerPlayerAttributeSet::PostAttributeChange(
	const FGameplayAttribute& Attribute,
	const float OldValue,
	const float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxRegenerativeArmorAttribute())
	{
		ClampRegenerativeArmor();
	}
}

void UTerPlayerAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	ClampRegenerativeArmor();
}

void UTerPlayerAttributeSet::ClampRegenerativeArmor()
{
	SetRegenerativeArmor(FMath::Clamp(GetRegenerativeArmor(), 0.0f, GetMaxRegenerativeArmor()));
}
