#pragma once

#include "AbilitySystem/TerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "TerCharacterAttributeSet.generated.h"

struct FGameplayEffectSpec;

DECLARE_MULTICAST_DELEGATE_TwoParams(FTerIncomingDamageDelegate, const FGameplayEffectSpec&, float);

#define TER_CHARACTER_ATTRIBUTE_ACCESSORS(Name) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UTerCharacterAttributeSet, Name) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

/** Base combat attributes shared by player and monster AttributeSets. */
UCLASS()
class TERGAME_API UTerCharacterAttributeSet : public UTerAttributeSet
{
	GENERATED_BODY()

public:
	UTerCharacterAttributeSet();
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	UPROPERTY(BlueprintReadOnly, Category="Character")
	FGameplayAttributeData Health;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(Health)

	UPROPERTY(BlueprintReadOnly, Category="Character")
	FGameplayAttributeData MaxHealth;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(MaxHealth)

	UPROPERTY(BlueprintReadOnly, Category="Character")
	FGameplayAttributeData Poise;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(Poise)

	UPROPERTY(BlueprintReadOnly, Category="Character")
	FGameplayAttributeData MaxPoise;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(MaxPoise)

	/** Equipment budget. Lowering it never removes already committed equipment. */
	UPROPERTY(BlueprintReadOnly, Category="Character")
	FGameplayAttributeData MaxPower;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(MaxPower)

	/** Transient GE execution output consumed during PostGameplayEffectExecute. */
	UPROPERTY()
	FGameplayAttributeData IncomingDamage;
	TER_CHARACTER_ATTRIBUTE_ACCESSORS(IncomingDamage)

	FTerIncomingDamageDelegate& GetIncomingDamageDelegate() { return IncomingDamageDelegate; }

protected:
	void ClampCurrentAttributes();

private:
	FTerIncomingDamageDelegate IncomingDamageDelegate;
};

#undef TER_CHARACTER_ATTRIBUTE_ACCESSORS
