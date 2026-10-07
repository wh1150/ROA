#include "Combat/Damage/TerGE_PoiseDamage.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "Combat/TerCombatGameplayTags.h"

UTerGE_PoiseDamage::UTerGE_PoiseDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat SetByCallerMagnitude;
	SetByCallerMagnitude.DataTag = TerCombatGameplayTags::Data_PoiseDamage;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerCharacterAttributeSet::GetPoiseAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCallerMagnitude);
}
