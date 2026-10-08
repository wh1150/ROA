#include "AbilitySystem/TerPlayerAttributeSet.h"

UTerPlayerAttributeSet::UTerPlayerAttributeSet()
{
	InitAttackPower(300.0f);
	InitImpactPower(30.0f);
	InitMaxRegenerativeArmor(50.0f);
	InitRegenerativeArmor(50.0f);
}

void UTerPlayerAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetRegenerativeArmorAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxRegenerativeArmor());
	}
	else if (Attribute == GetMaxRegenerativeArmorAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
	else if (Attribute == GetAttackPowerAttribute() || Attribute == GetImpactPowerAttribute())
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
