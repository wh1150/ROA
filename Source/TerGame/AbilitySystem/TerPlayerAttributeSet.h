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
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** Equipment budget. Lowering it never removes already committed equipment. */
	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData MaxPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(MaxPower)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData AttackPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(AttackPower)

	/** 1 is the authored rate; sampled when a Ter Attack Speed notify window begins. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Attack Speed")
	FGameplayAttributeData AttackSpeedMultiplier;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(AttackSpeedMultiplier)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData ImpactPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(ImpactPower)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData RegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(RegenerativeArmor)

	UPROPERTY(BlueprintReadOnly, Category="Player")
	FGameplayAttributeData MaxRegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(MaxRegenerativeArmor)

	/** Added to the movement profile maximum; fractional charges are rounded down by the reader. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Dash")
	FGameplayAttributeData DashMaxChargesBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(DashMaxChargesBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Dash")
	FGameplayAttributeData DashDistanceMultiplier;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(DashDistanceMultiplier)

	/** Seconds added to the authored guard window at window creation. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Guard")
	FGameplayAttributeData PerfectGuardDurationBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(PerfectGuardDurationBonus)

	/** Fractional damage bonuses: 0.2 adds 20 percent to pre-defense damage. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Damage")
	FGameplayAttributeData NormalTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(NormalTargetDamageBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Damage")
	FGameplayAttributeData EliteTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(EliteTargetDamageBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Damage")
	FGameplayAttributeData BossTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(BossTargetDamageBonus)

private:
	void ClampGearAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;
	void ClampRegenerativeArmor();
};

#undef TER_PLAYER_ATTRIBUTE_ACCESSORS
