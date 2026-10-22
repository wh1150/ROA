#include "AbilitySystem/TerCharacterAttributeSet.h"

#include "GameplayEffectExtension.h"

UTerCharacterAttributeSet::UTerCharacterAttributeSet()
{
	InitMaxHealth(100.0f);
	InitHealth(100.0f);
	InitMaxPoise(100.0f);
	InitPoise(100.0f);
	InitIncomingDamage(0.0f);
	InitMaxPower(0.0f);
}

void UTerCharacterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxHealth());
	}
	else if (Attribute == GetPoiseAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxPoise());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(1.0f, NewValue);
	}
	else if (Attribute == GetMaxPoiseAttribute())
	{
		NewValue = FMath::Max(1.0f, NewValue);
	}
	else if (Attribute == GetIncomingDamageAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
	else if (Attribute == GetMaxPowerAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
}

void UTerCharacterAttributeSet::PostAttributeChange(
	const FGameplayAttribute& Attribute,
	const float OldValue,
	const float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxHealthAttribute() || Attribute == GetMaxPoiseAttribute())
	{
		ClampCurrentAttributes();
	}
}

void UTerCharacterAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float ExecutedDamage = FMath::Max(0.0f, GetIncomingDamage());
		SetIncomingDamage(0.0f);
		IncomingDamageDelegate.Broadcast(Data.EffectSpec, ExecutedDamage);
	}
	ClampCurrentAttributes();
}

void UTerCharacterAttributeSet::ClampCurrentAttributes()
{
	SetHealth(FMath::Clamp(GetHealth(), 0.0f, GetMaxHealth()));
	SetPoise(FMath::Clamp(GetPoise(), 0.0f, GetMaxPoise()));
}
