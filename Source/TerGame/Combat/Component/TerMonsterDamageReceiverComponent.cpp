#include "Combat/Component/TerMonsterDamageReceiverComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Data/TerHitEffectProfile.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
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

void UTerMonsterDamageReceiverComponent::SetHurtBoxDamageMultiplier(const UPrimitiveComponent* HurtBox, const float DamageMultiplier)
{
	if (!HurtBox) { return; }
	if (FMath::IsNearlyEqual(DamageMultiplier, 1.0f) || !FMath::IsFinite(DamageMultiplier)) { HurtBoxMultipliers.Remove(HurtBox); }
	else { HurtBoxMultipliers.Add(HurtBox, FMath::Max(0.0f, DamageMultiplier)); }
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
	
	// Dodge 시 무적 처리
	if (AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable))
	{
		FTerDamageResolution Resolution;
		Resolution.DefenseResult = ETerDamageDefenseResult::Dodged;
		NotifyCombatResolved(EffectContext, CombatHitData, Resolution, true, &Request);
		return true;
	}

	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	const bool bGuarding = CombatHitData.CanBeGuarded()
		&& IsHitInGuardArc(EffectContext, CombatHitData, Request.bUseAttackOriginForGuard)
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
	const FHitResult* WeakPointHit = EffectContext.GetHitResult();
	if (const float* HurtBoxMultiplier = WeakPointHit && !HurtBoxMultipliers.IsEmpty()
		? HurtBoxMultipliers.Find(WeakPointHit->GetComponent()) : nullptr)
	{
		FinalDamage *= *HurtBoxMultiplier;
	}

	if (Request.SwingTargetState.IsValid())
	{
		Request.SwingTargetState->ArmorDamage = FinalDamage;
		Request.SwingTargetState->bHasArmorDamage = true;
	}
	UBossArmorComponent* MonsterArmor = MonsterArmorComponent.Get();
	bool bHadApplicableArmor = false;
	if (MonsterArmor && bHitsConsumeArmor)
	{
		// D9: one scalar, captured after guard and before any armor multiplier.
		const float ArmorDamage = FMath::IsFinite(FinalDamage) ? FMath::Max(0.0f, FinalDamage) : 0.0f;
		const FHitResult* HitResult = EffectContext.GetHitResult();
		const FBossArmorHitResult ArmorResult = MonsterArmor->ResolveArmorHit(
			HitResult ? HitResult->GetComponent() : nullptr,
			ArmorDamage,
			Request.SwingTargetState.IsValid() ? &Request.SwingTargetState->AppliedArmorEntries : nullptr,
			true,
			HitArmorDamageMultiplier);
		FinalDamage = ArmorResult.Damage;
		bHadApplicableArmor = ArmorResult.bHadApplicableArmor;
		Resolution.ArmorHitVFXProfile = ArmorResult.HitVFXOverrideProfile;
		Resolution.bArmorDepleted = ArmorResult.bAnyEntryDepleted;
		Resolution.bShouldReactToArmorDepletion = ArmorResult.bShouldReactToDepletion;
		Resolution.bHasArmorDepletedReactionMontages = ArmorResult.bHasDepletionReactionMontages;
		Resolution.ArmorDepletedReactionMontages = ArmorResult.DepletionReactionMontages;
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
				bHadApplicableArmor,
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
	NotifyCombatResolved(EffectContext, CombatHitData, Resolution, true, &Request);
	return true;
}

bool UTerMonsterDamageReceiverComponent::ResolveArmorOnlyHit(
	const FTerCombatHitRequest& Request,
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData)
{
	// Dodge 시 무적 처리
	const UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable))
	{
		return true;
	}
	// 장갑을 피격으로 깎지 않는 소유자에게는 장갑 전용 후속 접촉이 아무것도 하지 않는다.
	if (!bHitsConsumeArmor)
	{
		return false;
	}

	UBossArmorComponent* Armor = MonsterArmorComponent.Get();
	const FHitResult* Hit = EffectContext.GetHitResult();
	if (!Armor || !Hit || !Cast<UAIHurtboxComponent>(Hit->GetComponent())
		|| Hit->GetComponent()->GetOwner() != GetOwner())
	{
		return false;
	}
	const float IncomingArmorDamage = Request.SwingTargetState->ArmorDamage;
	const float ArmorDamage = FMath::IsFinite(IncomingArmorDamage)
		? FMath::Max(0.0f, IncomingArmorDamage) : 0.0f;
	const int32 PreviousAppliedEntryCount = Request.SwingTargetState->AppliedArmorEntries.Num();
	const FBossArmorHitResult ArmorResult = Armor->ResolveArmorHit(Hit->GetComponent(),
		ArmorDamage, &Request.SwingTargetState->AppliedArmorEntries, false, HitArmorDamageMultiplier);

	FTerDamageResolution Resolution;
	Resolution.bArmorOnly = true;
	Resolution.ArmorHitVFXProfile = ArmorResult.HitVFXOverrideProfile;
	Resolution.bArmorDepleted = ArmorResult.bAnyEntryDepleted;
	Resolution.bShouldReactToArmorDepletion = ArmorResult.bShouldReactToDepletion;
	Resolution.bHasArmorDepletedReactionMontages = ArmorResult.bHasDepletionReactionMontages;
	Resolution.ArmorDepletedReactionMontages = ArmorResult.DepletionReactionMontages;
	if (ArmorResult.bHadApplicableArmor &&
		Request.SwingTargetState->AppliedArmorEntries.Num() > PreviousAppliedEntryCount)
	{
		PlayHitVFX(EffectContext, CombatHitData, Resolution, &Request);
	}
	if (Resolution.bShouldReactToArmorDepletion)
	{
		NotifyCombatResolved(
			EffectContext, CombatHitData, Resolution, false, &Request);
	}
	else if (Resolution.bArmorDepleted)
	{
		// 피격자 처리를 반복하지 않고 공격자에게 장갑 파괴 결과만 전달한다.
		NotifyAttackResolved(EffectContext, CombatHitData, Resolution);
	}
	return true;
}
