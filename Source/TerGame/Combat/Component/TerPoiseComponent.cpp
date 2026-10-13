#include "Combat/Component/TerPoiseComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

UTerPoiseComponent::UTerPoiseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerPoiseComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
}

void UTerPoiseComponent::UninitializeFromAbilitySystem()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
		World->GetTimerManager().ClearTimer(ReactionImmunityTimerHandle);
	}

	AbilitySystemComponent.Reset();
	ClearAttackHyperArmor();
	bReactionImmune = false;
}

FTerPoiseDamageResult UTerPoiseComponent::ApplyPoiseDamage(
	const FGameplayEffectSpecHandle& PoiseDamageSpec,
	const bool bHasArmor,
	const float DamageMultiplier)
{
	FTerPoiseDamageResult Result;
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	const AActor* Owner = GetOwner();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority() || bReactionImmune || !PoiseDamageSpec.IsValid())
	{
		return Result;
	}

	const FGameplayEffectSpec* IncomingSpec = PoiseDamageSpec.Data.Get();
	if (!IncomingSpec || !IncomingSpec->Def || !IncomingSpec->Def->IsA<UTerGE_PoiseDamage>())
	{
		return Result;
	}

	const float RequestedDamage = IncomingSpec->GetSetByCallerMagnitude(
		TerCombatGameplayTags::Data_PoiseDamage, false, 0.0f);
	if (!FMath::IsFinite(RequestedDamage) || RequestedDamage <= 0.0f)
	{
		return Result;
	}

	const float PoiseBefore = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute());
	if (PoiseBefore <= 0.0f)
	{
		return Result;
	}

	const float SafeDamageMultiplier = FMath::IsFinite(DamageMultiplier)
		? FMath::Clamp(DamageMultiplier, 0.0f, 1.0f)
		: 1.0f;
	const float MitigatedDamage = RequestedDamage
		* GetEffectiveHyperArmorMultiplier(bHasArmor)
		* SafeDamageMultiplier;
	if (MitigatedDamage <= 0.0f)
	{
		return Result;
	}

	FGameplayEffectSpec AppliedSpec(*IncomingSpec);
	AppliedSpec.SetSetByCallerMagnitude(TerCombatGameplayTags::Data_PoiseDamage, -MitigatedDamage);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(AppliedSpec);

	const float PoiseAfter = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute());
	Result.AppliedDamage = FMath::Max(0.0f, PoiseBefore - PoiseAfter);
	if (Result.AppliedDamage <= 0.0f)
	{
		return Result;
	}

	Result.bBroken = PoiseAfter <= 0.0f;
	if (Result.bBroken)
	{
		Result.BreakOverflow = FMath::Max(0.0f, MitigatedDamage - PoiseBefore);
		RestorePoiseByRatio(BreakRecoveryRatio);
		UWorld* World = GetWorld();
		bReactionImmune = World && ReactionImmunityDuration > 0.0f;
		if (bReactionImmune)
		{
			World->GetTimerManager().SetTimer(
				ReactionImmunityTimerHandle,
				this,
				&ThisClass::EndReactionImmunity,
				ReactionImmunityDuration,
				false);
		}
	}
	ScheduleFullRecovery();

	return Result;
}

FTerHyperArmorHandle UTerPoiseComponent::AddAttackHyperArmor(const float Multiplier)
{
	FTerHyperArmorHandle Handle;
	Handle.Id = FGuid::NewGuid();
	AttackHyperArmorModifiers.Add(
		Handle.Id,
		FMath::IsFinite(Multiplier) ? FMath::Clamp(Multiplier, 0.0f, 1.0f) : 1.0f);
	return Handle;
}

bool UTerPoiseComponent::UpdateAttackHyperArmor(const FTerHyperArmorHandle Handle, const float Multiplier)
{
	float* ExistingMultiplier = AttackHyperArmorModifiers.Find(Handle.Id);
	if (!ExistingMultiplier)
	{
		return false;
	}
	*ExistingMultiplier = FMath::IsFinite(Multiplier) ? FMath::Clamp(Multiplier, 0.0f, 1.0f) : 1.0f;
	return true;
}

void UTerPoiseComponent::RemoveAttackHyperArmor(const FTerHyperArmorHandle Handle)
{
	AttackHyperArmorModifiers.Remove(Handle.Id);
}

void UTerPoiseComponent::ClearAttackHyperArmor()
{
	AttackHyperArmorModifiers.Reset();
	CompatibilityHyperArmorHandle = FTerHyperArmorHandle();
}

void UTerPoiseComponent::SetAttackHyperArmorMultiplier(const float InMultiplier)
{
	if (!CompatibilityHyperArmorHandle.IsValid())
	{
		CompatibilityHyperArmorHandle = AddAttackHyperArmor(InMultiplier);
		return;
	}
	UpdateAttackHyperArmor(CompatibilityHyperArmorHandle, InMultiplier);
}

void UTerPoiseComponent::ResetAttackHyperArmorMultiplier()
{
	RemoveAttackHyperArmor(CompatibilityHyperArmorHandle);
	CompatibilityHyperArmorHandle = FTerHyperArmorHandle();
}

float UTerPoiseComponent::GetEffectiveHyperArmorMultiplier(const bool bHasArmor) const
{
	const float ArmorMultiplier = bHasArmor
		? FMath::Clamp(ArmorHyperArmorMultiplier, 0.0f, 1.0f)
		: 1.0f;
	float EffectiveMultiplier = ArmorMultiplier;
	for (const TPair<FGuid, float>& Modifier : AttackHyperArmorModifiers)
	{
		EffectiveMultiplier = FMath::Min(EffectiveMultiplier, Modifier.Value);
	}
	return EffectiveMultiplier;
}

bool UTerPoiseComponent::IsReactionImmune() const
{
	return bReactionImmune;
}

void UTerPoiseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerPoiseComponent::ScheduleFullRecovery()
{
	if (RecoveryDelay <= 0.0f)
	{
		RestorePoiseToMaximum();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&ThisClass::RestorePoiseToMaximum,
			RecoveryDelay,
			false);
	}
}

void UTerPoiseComponent::RestorePoiseToMaximum()
{
	RestorePoiseByRatio(1.0f);
}

void UTerPoiseComponent::RestorePoiseByRatio(const float Ratio)
{
	if (UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem())
	{
		const float MaxPoise = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxPoiseAttribute());
		AbilitySystem->SetNumericAttributeBase(
			UTerCharacterAttributeSet::GetPoiseAttribute(),
			MaxPoise * FMath::Clamp(Ratio, 0.0f, 1.0f));
	}
}

void UTerPoiseComponent::EndReactionImmunity()
{
	bReactionImmune = false;
}

UAbilitySystemComponent* UTerPoiseComponent::GetInitializedAbilitySystem() const
{
	return AbilitySystemComponent.Get();
}
