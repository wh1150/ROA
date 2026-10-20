#include "Combat/GAS/TerGE_ArmorDamage.h"

#include "Combat/TerCombatGameplayTags.h"

UTerGE_ArmorDamage::UTerGE_ArmorDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
}

FGameplayEffectSpec UTerGE_ArmorDamage::MakeDamageSpec(
	const float Damage, const FGameplayEffectContextHandle& Context)
{
	FGameplayEffectSpec Spec(GetDefault<UTerGE_ArmorDamage>(), Context, 1.0f);
	Spec.SetSetByCallerMagnitude(TerCombatGameplayTags::Data_ArmorDamage,
		FMath::IsFinite(Damage) ? FMath::Max(0.0f, Damage) : 0.0f);
	return Spec;
}

float UTerGE_ArmorDamage::GetDamage(const FGameplayEffectSpec& Spec)
{
	if (!Spec.Def || !Spec.Def->IsA<UTerGE_ArmorDamage>())
	{
		return 0.0f;
	}
	const float Damage = Spec.GetSetByCallerMagnitude(TerCombatGameplayTags::Data_ArmorDamage, false, 0.0f);
	return FMath::IsFinite(Damage) ? FMath::Max(0.0f, Damage) : 0.0f;
}
