#include "Combat/Component/TerMonsterDamageReceiverComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_ArmorDamage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Actor.h"

void UTerMonsterDamageReceiverComponent::InitializeWithAbilitySystem(
	UAbilitySystemComponent* InAbilitySystemComponent)
{
	Super::InitializeWithAbilitySystem(InAbilitySystemComponent);
	MonsterArmorComponent = GetOwner()
		? GetOwner()->FindComponentByClass<UBossArmorComponent>()
		: nullptr;
}

void UTerMonsterDamageReceiverComponent::UninitializeFromAbilitySystem()
{
	MonsterArmorComponent.Reset();
	Super::UninitializeFromAbilitySystem();
}

bool UTerMonsterDamageReceiverComponent::ResolveCombatHit(
	const FTerCombatHitRequest& Request,
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const float IncomingDamage)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	AActor* Owner = GetOwner();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority())
	{
		return false;
	}

	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	const bool bHasArmorSpec = Request.ArmorDamageSpec.IsValid()
		&& Request.ArmorDamageSpec.Data->Def
		&& Request.ArmorDamageSpec.Data->Def->IsA<UTerGE_ArmorDamage>();
	const bool bGuarding = CombatHitData.CanBeGuarded()
		&& IsSourceInGuardArc(EffectContext)
		&& AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Guarding);

	FTerDamageResolution Resolution;
	if (bGuarding)
	{
		Resolution.DefenseResult = ETerDamageDefenseResult::Guarded;
	}

	float FinalDamage = FMath::IsFinite(IncomingDamage)
		? FMath::Max(0.0f, IncomingDamage)
		: 0.0f;
	if (bGuarding)
	{
		FinalDamage *= FMath::Clamp(GuardDamageMultiplier, 0.0f, 1.0f);
	}

	UBossArmorComponent* MonsterArmor = MonsterArmorComponent.Get();
	const bool bHadMonsterArmor = MonsterArmor && MonsterArmor->HasAnyArmor();
	if (MonsterArmor)
	{
		FinalDamage = MonsterArmor->MitigateDamage(FinalDamage);
		if (bHasArmorSpec)
		{
			ApplyMonsterArmorDamage(Request.ArmorDamageSpec);
			Resolution.bArmorDepleted = bHadMonsterArmor && !MonsterArmor->HasAnyArmor();
		}
	}

	ApplyHealthDamage(FinalDamage, Resolution);
	if (bHasPoiseSpec)
	{
		if (UTerPoiseComponent* Poise = GetPoiseComponent())
		{
			const float GuardMultiplier = bGuarding
				? FMath::Clamp(GuardPoiseDamageMultiplier, 0.0f, 1.0f)
				: 1.0f;
			const FTerPoiseDamageResult PoiseResult = Poise->ApplyPoiseDamage(
				Request.PoiseDamageSpec,
				bHadMonsterArmor,
				GuardMultiplier);
			Resolution.PoiseDamage = PoiseResult.AppliedDamage;
			Resolution.bPoiseBroken = PoiseResult.bBroken;
			Resolution.PoiseBreakOverflow = PoiseResult.BreakOverflow;
			if (bGuarding && PoiseResult.bBroken)
			{
				Resolution.DefenseResult = ETerDamageDefenseResult::GuardBroken;
			}
		}
	}

	Resolution.bKilled = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute()) <= 0.0f;
	NotifyCombatResolved(EffectContext, CombatHitData, Resolution);
	return true;
}

bool UTerMonsterDamageReceiverComponent::ApplyMonsterArmorDamage(
	const FGameplayEffectSpecHandle& ArmorDamageSpec) const
{
	UBossArmorComponent* MonsterArmor = MonsterArmorComponent.Get();
	if (!MonsterArmor || !ArmorDamageSpec.IsValid())
	{
		return false;
	}

	const FGameplayEffectSpec* Spec = ArmorDamageSpec.Data.Get();
	const auto ReadCount = [Spec](const FGameplayTag& Tag)
	{
		const float Value = Spec->GetSetByCallerMagnitude(Tag, false, 0.0f);
		return FMath::IsFinite(Value) ? FMath::Max(0, FMath::RoundToInt(Value)) : 0;
	};
	return MonsterArmor->ApplyArmorDamage(
		ReadCount(TerCombatGameplayTags::Data_ArmorDamage_Weak),
		ReadCount(TerCombatGameplayTags::Data_ArmorDamage_Strong),
		ReadCount(TerCombatGameplayTags::Data_ArmorDamage_Special));
}
