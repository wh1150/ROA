#include "Items/GAS/TerGE_ItemHeal.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "Items/TerItemTags.h"

UTerGE_ItemHeal::UTerGE_ItemHeal()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat SetByCallerMagnitude;
	SetByCallerMagnitude.DataTag = TerItemTags::Data_HealAmount;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerCharacterAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCallerMagnitude);
}
