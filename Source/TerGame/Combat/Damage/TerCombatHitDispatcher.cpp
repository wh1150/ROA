#include "Combat/Damage/TerCombatHitDispatcher.h"

#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_ArmorDamage.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"

namespace TerCombatHitDispatcherPrivate
{
	float GetNonNegativeFinite(const float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 0.0f;
	}
}

bool FTerCombatHitDispatcher::Dispatch(const FTerCombatHitDispatchParams& Params)
{
	UAbilitySystemComponent* SourceAbilitySystem = Params.SourceAbilitySystem;
	ITerDamageable* Damageable = Cast<ITerDamageable>(Params.Target);
	if (!IsValid(SourceAbilitySystem) || !IsValid(Params.Target) || !Damageable)
	{
		return false;
	}

	const float FixedDamage = TerCombatHitDispatcherPrivate::GetNonNegativeFinite(Params.FixedDamage);
	const float AttackPowerMultiplier = TerCombatHitDispatcherPrivate::GetNonNegativeFinite(Params.AttackPowerMultiplier);
	const float PoiseDamage = TerCombatHitDispatcherPrivate::GetNonNegativeFinite(Params.PoiseDamage);
	const int32 WeakArmorDamage = FMath::Max(0, Params.WeakArmorDamage);
	const int32 StrongArmorDamage = FMath::Max(0, Params.StrongArmorDamage);
	const int32 SpecialArmorDamage = FMath::Max(0, Params.SpecialArmorDamage);
	const bool bHasDamage = FixedDamage > 0.0f || AttackPowerMultiplier > 0.0f;
	const bool bHasPoiseDamage = PoiseDamage > 0.0f;
	const bool bHasArmorDamage = WeakArmorDamage > 0 || StrongArmorDamage > 0 || SpecialArmorDamage > 0;
	if (!bHasDamage && !bHasPoiseDamage && !bHasArmorDamage)
	{
		return false;
	}

	FGameplayEffectContextHandle EffectContext = SourceAbilitySystem->MakeEffectContext();
	FTerGameplayEffectContext* CombatEffectContext = FTerGameplayEffectContext::Extract(EffectContext);
	if (!CombatEffectContext)
	{
		return false;
	}

	EffectContext.AddHitResult(Params.HitResult);
	FTerCombatHitData CombatHitData;
	CombatHitData.SetHitId(Params.HitId);
	CombatHitData.SetAttackDirection(Params.AttackDirection.ContainsNaN() ? FVector::ZeroVector : Params.AttackDirection);
	CombatHitData.SetCanBeGuarded(Params.bCanBeGuarded);
	CombatHitData.AttackType = Params.AttackType;
	CombatEffectContext->SetCombatHitData(CombatHitData);

	FTerCombatHitRequest Request;
	if (bHasDamage)
	{
		Request.DamageSpec = SourceAbilitySystem->MakeOutgoingSpec(UTerGE_Damage::StaticClass(), 1.0f, EffectContext);
		if (!Request.DamageSpec.IsValid())
		{
			return false;
		}
		Request.DamageSpec.Data->SetSetByCallerMagnitude(TerCombatGameplayTags::Data_Damage_Fixed, FixedDamage);
		Request.DamageSpec.Data->SetSetByCallerMagnitude(
			TerCombatGameplayTags::Data_Damage_AttackPowerMultiplier, AttackPowerMultiplier);
	}
	if (bHasPoiseDamage)
	{
		Request.PoiseDamageSpec = SourceAbilitySystem->MakeOutgoingSpec(UTerGE_PoiseDamage::StaticClass(), 1.0f, EffectContext);
		if (!Request.PoiseDamageSpec.IsValid())
		{
			return false;
		}
		Request.PoiseDamageSpec.Data->SetSetByCallerMagnitude(TerCombatGameplayTags::Data_PoiseDamage, PoiseDamage);
	}
	if (bHasArmorDamage)
	{
		Request.ArmorDamageSpec = SourceAbilitySystem->MakeOutgoingSpec(UTerGE_ArmorDamage::StaticClass(), 1.0f, EffectContext);
		if (!Request.ArmorDamageSpec.IsValid())
		{
			return false;
		}
		Request.ArmorDamageSpec.Data->SetSetByCallerMagnitude(
			TerCombatGameplayTags::Data_ArmorDamage_Weak, static_cast<float>(WeakArmorDamage));
		Request.ArmorDamageSpec.Data->SetSetByCallerMagnitude(
			TerCombatGameplayTags::Data_ArmorDamage_Strong, static_cast<float>(StrongArmorDamage));
		Request.ArmorDamageSpec.Data->SetSetByCallerMagnitude(
			TerCombatGameplayTags::Data_ArmorDamage_Special, static_cast<float>(SpecialArmorDamage));
	}

	return Damageable->ReceiveCombatHit(Request);
}
