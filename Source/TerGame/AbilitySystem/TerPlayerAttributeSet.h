#pragma once

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "TerPlayerAttributeSet.generated.h"

#define TER_PLAYER_ATTRIBUTE_ACCESSORS(Name) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UTerPlayerAttributeSet, Name) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

/** Player-only combat attributes, including equipment-driven offense and regenerative armor. */
UCLASS()
class TERGAME_API UTerPlayerAttributeSet : public UTerCharacterAttributeSet
{
	GENERATED_BODY()

public:
	UTerPlayerAttributeSet();
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData AttackPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(AttackPower)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData ImpactPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(ImpactPower)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData RegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(RegenerativeArmor)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData MaxRegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(MaxRegenerativeArmor)

private:
	void ClampRegenerativeArmor();
};

#undef TER_PLAYER_ATTRIBUTE_ACCESSORS
