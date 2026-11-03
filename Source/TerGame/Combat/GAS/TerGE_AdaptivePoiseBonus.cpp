#include "Combat/GAS/TerGE_AdaptivePoiseBonus.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "Combat/TerCombatGameplayTags.h"

UTerGE_AdaptivePoiseBonus::UTerGE_AdaptivePoiseBonus()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	FSetByCallerFloat SetByCallerMagnitude;
	SetByCallerMagnitude.DataTag = TerCombatGameplayTags::Data_AdaptivePoiseBonus;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerCharacterAttributeSet::GetMaxPoiseAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCallerMagnitude);
}
