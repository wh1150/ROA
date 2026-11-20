#include "Items/GAS/TerGEComponent_RegenerativeArmorNotFull.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGEComponent_RegenerativeArmorNotFull)

bool UTerGEComponent_RegenerativeArmorNotFull::CanGameplayEffectApply(
	const FActiveGameplayEffectsContainer& ActiveGEContainer, const FGameplayEffectSpec& GESpec) const
{
	const UAbilitySystemComponent* ASC = ActiveGEContainer.Owner;
	if (!ASC || !ASC->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()))
	{
		return false;
	}
	return ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())
		< ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
}
