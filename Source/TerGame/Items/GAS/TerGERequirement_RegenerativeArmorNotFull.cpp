#include "Items/GAS/TerGERequirement_RegenerativeArmorNotFull.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGERequirement_RegenerativeArmorNotFull)

bool UTerGERequirement_RegenerativeArmorNotFull::CanApplyGameplayEffect_Implementation(
	const UGameplayEffect* GameplayEffect, const FGameplayEffectSpec& Spec, UAbilitySystemComponent* ASC) const
{
	if (!ASC || !ASC->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()))
	{
		return false;
	}
	return ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())
		< ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
}
