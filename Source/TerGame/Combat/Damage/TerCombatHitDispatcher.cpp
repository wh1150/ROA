#include "Combat/Damage/TerCombatHitDispatcher.h"

#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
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
	const bool bHasDamage = FixedDamage > 0.0f || AttackPowerMultiplier > 0.0f;
	const bool bHasPoiseDamage = PoiseDamage > 0.0f;
	if (Params.bArmorOnly && (!Params.SwingTargetState.IsValid() || !Params.SwingTargetState->bHasArmorDamage))
	{
		return false;
	}
	if (!Params.bArmorOnly && !bHasDamage && !bHasPoiseDamage)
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
	const bool bHasAttackOrigin = Params.AttackOrigin.IsSet() && !Params.AttackOrigin.GetValue().ContainsNaN();
	if (bHasAttackOrigin)
	{
		EffectContext.AddOrigin(Params.AttackOrigin.GetValue());
	}
	if (Params.SourceObject) EffectContext.AddSourceObject(Params.SourceObject);
	FTerCombatHitData CombatHitData;
	CombatHitData.SetHitId(Params.HitId);
	CombatHitData.SetAttackSource(Params.AttackSource);
	CombatHitData.SetHitStop(Params.bHitStop);
	CombatHitData.SetAttackDirection(Params.AttackDirection.ContainsNaN() ? FVector::ZeroVector : Params.AttackDirection);
	CombatHitData.SetCanBeGuarded(Params.bCanBeGuarded);
	CombatHitData.SetPerfectGuardOnly(Params.bPerfectGuardOnly);
	CombatHitData.SetNormalGuardOnly(Params.bNormalGuardOnly);
	CombatHitData.SetUseAttackDirectionForGuard(Params.bUseAttackDirectionForGuard);
	CombatHitData.AttackType = Params.AttackType;
	CombatHitData.SetReactionStage(Params.ReactionStage);
	CombatHitData.AttackTag = Params.AttackTag;
	CombatHitData.HitScreenEffectOverride = Params.HitScreenEffectOverride;
	CombatEffectContext->SetCombatHitData(CombatHitData);

	FTerCombatHitRequest Request;
	Request.bUseAttackOriginForGuard = bHasAttackOrigin;
	Request.HitVFX = Params.HitVFX;
	Request.AttackVFXActor = Params.AttackVFXActor;
	Request.SwingTargetState = Params.SwingTargetState;
	Request.DroneParryAttack = Params.DroneParryAttack;
	Request.HeldParryAttack = Params.HeldParryAttack;
	Request.DroneBulletInterval = Params.DroneBulletInterval;
	Request.ReflectableShot = Params.ReflectableShot;
	if (Params.bArmorOnly)
	{
		Request.bArmorOnly = true;
		Request.ArmorHitContext = EffectContext;
		return Damageable->ReceiveCombatHit(Request);
	}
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

	return Damageable->ReceiveCombatHit(Request);
}
