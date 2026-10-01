#pragma once

#include "AbilitySystem/TerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "BossAttributeSet.generated.h"

#define BOSS_ATTRIBUTE_ACCESSORS(Name) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UBossAttributeSet, Name) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

// 일반 피격은 수치만 감소시킨다. 경직/사망 전환은 BossBaseCharacter가 담당한다.
UCLASS()
class TERGAME_API UBossAttributeSet : public UTerAttributeSet
{
	GENERATED_BODY()

public:
	UBossAttributeSet();
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	FGameplayAttributeData Health;
	BOSS_ATTRIBUTE_ACCESSORS(Health)

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	FGameplayAttributeData MaxHealth;
	BOSS_ATTRIBUTE_ACCESSORS(MaxHealth)

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	FGameplayAttributeData Poise;
	BOSS_ATTRIBUTE_ACCESSORS(Poise)

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	FGameplayAttributeData MaxPoise;
	BOSS_ATTRIBUTE_ACCESSORS(MaxPoise)
};

#undef BOSS_ATTRIBUTE_ACCESSORS
