#include "Boss/BossAttributeSet.h"

#include "GameplayEffectExtension.h"

UBossAttributeSet::UBossAttributeSet()
{
	InitMaxHealth(1000.0f);
	InitHealth(1000.0f);
	InitMaxPoise(100.0f);
	InitPoise(100.0f);
}

void UBossAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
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
	else if (Attribute == GetMaxHealthAttribute() || Attribute == GetMaxPoiseAttribute())
	{
		NewValue = FMath::Max(1.0f, NewValue);
	}
}

void UBossAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	// Instant GE의 BaseValue도 유효 범위로 보정한다.
	SetHealth(FMath::Clamp(GetHealth(), 0.0f, GetMaxHealth()));
	SetPoise(FMath::Clamp(GetPoise(), 0.0f, GetMaxPoise()));
}
