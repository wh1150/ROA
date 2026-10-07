#include "Combat/Component/TerDamageReceiverComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Boss/BossArmorComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_ArmorDamage.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Actor.h"

UTerDamageReceiverComponent::UTerDamageReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerDamageReceiverComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	if (InAbilitySystemComponent)
	{
		CharacterAttributes = const_cast<UTerCharacterAttributeSet*>(
			InAbilitySystemComponent->GetSet<UTerCharacterAttributeSet>());
		if (UTerCharacterAttributeSet* Attributes = CharacterAttributes.Get())
		{
			IncomingDamageDelegateHandle = Attributes->GetIncomingDamageDelegate().AddUObject(
				this, &ThisClass::HandleIncomingDamageExecuted);
		}
	}
	if (AActor* Owner = GetOwner())
	{
		PoiseComponent = Owner->FindComponentByClass<UTerPoiseComponent>();
		CombatComponent = Owner->FindComponentByClass<UTerCombatComponent>();
		MonsterArmorComponent = Owner->FindComponentByClass<UBossArmorComponent>();
	}
}

void UTerDamageReceiverComponent::UninitializeFromAbilitySystem()
{
	if (UTerCharacterAttributeSet* Attributes = CharacterAttributes.Get(); IncomingDamageDelegateHandle.IsValid())
	{
		Attributes->GetIncomingDamageDelegate().Remove(IncomingDamageDelegateHandle);
	}
	IncomingDamageDelegateHandle.Reset();
	PendingDamageExecutions.Reset();
	AbilitySystemComponent.Reset();
	CharacterAttributes.Reset();
	PoiseComponent.Reset();
	CombatComponent.Reset();
	MonsterArmorComponent.Reset();
}

bool UTerDamageReceiverComponent::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	AActor* Owner = GetOwner();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority())
	{
		return false;
	}
	if (const UTerCombatComponent* Combat = CombatComponent.Get(); Combat && Combat->IsDead())
	{
		return false;
	}

	const bool bHasDamageSpec = Request.DamageSpec.IsValid()
		&& Request.DamageSpec.Data->Def
		&& Request.DamageSpec.Data->Def->IsA<UTerGE_Damage>();
	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	const bool bHasArmorSpec = Request.ArmorDamageSpec.IsValid()
		&& Request.ArmorDamageSpec.Data->Def
		&& Request.ArmorDamageSpec.Data->Def->IsA<UTerGE_ArmorDamage>();
	if (!bHasDamageSpec && !bHasPoiseSpec && !bHasArmorSpec)
	{
		return false;
	}

	if (bHasDamageSpec)
	{
		FPendingDamageExecution PendingExecution;
		PendingDamageExecutions.Add(&PendingExecution);
		AbilitySystem->ApplyGameplayEffectSpecToSelf(*Request.DamageSpec.Data.Get());
		PendingDamageExecutions.Pop(EAllowShrinking::No);

		const FTerGameplayEffectContext* EffectContext = FTerGameplayEffectContext::Extract(
			PendingExecution.EffectContext);
		const FTerCombatHitData* CombatHitData = EffectContext
			? EffectContext->GetCombatHitData()
			: nullptr;
		return PendingExecution.bExecuted && EffectContext && CombatHitData
			&& ResolveCombatHit(Request, *EffectContext, *CombatHitData, PendingExecution.IncomingDamage);
	}

	const FTerGameplayEffectContext* EffectContext = GetGameplayEffectContext(Request);
	const FTerCombatHitData* CombatHitData = EffectContext
		? EffectContext->GetCombatHitData()
		: nullptr;
	return EffectContext && CombatHitData
		&& ResolveCombatHit(Request, *EffectContext, *CombatHitData, 0.0f);
}

bool UTerDamageReceiverComponent::ResolveCombatHit(
	const FTerCombatHitRequest& Request,
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const float IncomingDamage)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	AActor* Owner = GetOwner();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority())
	{
		return false;
	}
	if (const UTerCombatComponent* Combat = CombatComponent.Get(); Combat && Combat->IsDead())
	{
		return false;
	}

	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	const bool bHasArmorSpec = Request.ArmorDamageSpec.IsValid()
		&& Request.ArmorDamageSpec.Data->Def
		&& Request.ArmorDamageSpec.Data->Def->IsA<UTerGE_ArmorDamage>();

	FTerDamageResolution Resolution;
	const bool bHasPlayerArmorAttribute = AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const bool bInGuardArc = bHasPlayerArmorAttribute
		&& CombatHitData.CanBeGuarded()
		&& IsSourceInGuardArc(EffectContext);
	const bool bPerfectGuard = bInGuardArc
		&& AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard);
	const bool bGuarding = bInGuardArc
		&& (bPerfectGuard || AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Guarding));

	if (bPerfectGuard)
	{
		Resolution.DefenseResult = ETerDamageDefenseResult::PerfectGuard;
		ApplyPerfectGuardCounter(EffectContext, CombatHitData);
		if (UTerCombatComponent* Combat = CombatComponent.Get())
		{
			Combat->HandleDamageResolved(CombatHitData, Resolution);
		}
		return true;
	}

	UBossArmorComponent* MonsterArmor = MonsterArmorComponent.Get();
	const bool bHadMonsterArmor = MonsterArmor && MonsterArmor->HasAnyArmor();
	float FinalDamage = FMath::IsFinite(IncomingDamage) ? FMath::Max(0.0f, IncomingDamage) : 0.0f;
	if (MonsterArmor)
	{
		FinalDamage = MonsterArmor->MitigateDamage(FinalDamage);
		if (bHasArmorSpec)
		{
			ApplyMonsterArmorDamage(Request.ArmorDamageSpec);
			Resolution.bArmorDepleted = bHadMonsterArmor && !MonsterArmor->HasAnyArmor();
		}
	}

	bool bSuppressPoiseDamage = false;
	bool bGuardedWithArmor = false;
	float HealthDamageToApply = 0.0f;
	float RegenerativeArmorDamageToApply = 0.0f;
	if (bGuarding)
	{
		bSuppressPoiseDamage = true;
		const float CurrentArmor = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		if (CurrentArmor > 0.0f)
		{
			bGuardedWithArmor = true;
			RegenerativeArmorDamageToApply = FinalDamage * FMath::Clamp(GuardedDamageRatio, 0.0f, 1.0f);
		}
		else
		{
			Resolution.DefenseResult = ETerDamageDefenseResult::GuardBroken;
			HealthDamageToApply = FinalDamage;
		}
	}
	else if (bHasPlayerArmorAttribute)
	{
		const float CurrentArmor = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		if (CurrentArmor > 0.0f)
		{
			const float ArmorRatio = FMath::Clamp(UnguardedArmorDamageRatio, 0.0f, 1.0f);
			RegenerativeArmorDamageToApply = FinalDamage * ArmorRatio;
			HealthDamageToApply = FinalDamage * (1.0f - ArmorRatio);
		}
		else
		{
			HealthDamageToApply = FinalDamage;
		}
	}
	else
	{
		HealthDamageToApply = FinalDamage;
	}

	ApplyResolvedAttributeDamage(
		HealthDamageToApply,
		RegenerativeArmorDamageToApply,
		Resolution);

	if (bGuardedWithArmor)
	{
		const float RemainingArmor = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		Resolution.DefenseResult = RemainingArmor <= 0.0f
			? ETerDamageDefenseResult::GuardBroken
			: ETerDamageDefenseResult::Guarded;
	}

	if (!bSuppressPoiseDamage && bHasPoiseSpec)
	{
		if (UTerPoiseComponent* Poise = PoiseComponent.Get())
		{
			const FTerPoiseDamageResult PoiseResult = Poise->ApplyPoiseDamage(
				Request.PoiseDamageSpec, bHadMonsterArmor);
			Resolution.PoiseDamage = PoiseResult.AppliedDamage;
			Resolution.bPoiseBroken = PoiseResult.bBroken;
		}
	}

	Resolution.bKilled = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) <= 0.0f;
	if (UTerCombatComponent* Combat = CombatComponent.Get())
	{
		Combat->HandleDamageResolved(CombatHitData, Resolution);
	}
	return true;
}

void UTerDamageReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerDamageReceiverComponent::HandleIncomingDamageExecuted(
	const FGameplayEffectSpec& DamageSpec,
	const float IncomingDamage)
{
	if (PendingDamageExecutions.IsEmpty())
	{
		return;
	}

	FPendingDamageExecution* PendingExecution = PendingDamageExecutions.Last();
	if (!PendingExecution || !DamageSpec.Def || !DamageSpec.Def->IsA<UTerGE_Damage>())
	{
		return;
	}

	PendingExecution->EffectContext = DamageSpec.GetContext();
	PendingExecution->IncomingDamage += FMath::IsFinite(IncomingDamage)
		? FMath::Max(0.0f, IncomingDamage)
		: 0.0f;
	PendingExecution->bExecuted = true;
}

const FTerGameplayEffectContext* UTerDamageReceiverComponent::GetGameplayEffectContext(
	const FTerCombatHitRequest& Request) const
{
	const FGameplayEffectSpecHandle* Specs[] =
	{
		&Request.DamageSpec,
		&Request.PoiseDamageSpec,
		&Request.ArmorDamageSpec,
		&Request.KnockbackSpec
	};
	for (const FGameplayEffectSpecHandle* Spec : Specs)
	{
		if (Spec->IsValid())
		{
			return FTerGameplayEffectContext::Extract(Spec->Data->GetContext());
		}
	}
	return nullptr;
}

bool UTerDamageReceiverComponent::IsSourceInGuardArc(const FTerGameplayEffectContext& EffectContext) const
{
	const AActor* Owner = GetOwner();
	const AActor* Source = EffectContext.GetEffectCauser();
	if (!Source)
	{
		Source = EffectContext.GetOriginalInstigator();
	}
	if (!Owner || !Source || Source == Owner)
	{
		return false;
	}

	const FVector ToSource = (Source->GetActorLocation() - Owner->GetActorLocation()).GetSafeNormal2D();
	return !ToSource.IsNearlyZero() && FVector::DotProduct(Owner->GetActorForwardVector(), ToSource) >= 0.0f;
}

void UTerDamageReceiverComponent::ApplyResolvedAttributeDamage(
	const float HealthDamage,
	const float RegenerativeArmorDamage,
	FTerDamageResolution& OutResolution) const
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || (HealthDamage <= 0.0f && RegenerativeArmorDamage <= 0.0f))
	{
		return;
	}

	const float HealthBefore = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const bool bHasRegenerativeArmor = AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float RegenerativeArmorBefore = bHasRegenerativeArmor
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())
		: 0.0f;

	if (HealthDamage > 0.0f)
	{
		AbilitySystem->ApplyModToAttribute(
			UTerCharacterAttributeSet::GetHealthAttribute(),
			EGameplayModOp::Additive,
			-FMath::Max(0.0f, HealthDamage));
	}
	if (bHasRegenerativeArmor && RegenerativeArmorDamage > 0.0f)
	{
		AbilitySystem->ApplyModToAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
			EGameplayModOp::Additive,
			-FMath::Max(0.0f, RegenerativeArmorDamage));
	}

	const float HealthAfter = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	OutResolution.HealthDamage = FMath::Max(0.0f, HealthBefore - HealthAfter);
	if (bHasRegenerativeArmor)
	{
		const float RegenerativeArmorAfter = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		OutResolution.RegenerativeArmorDamage = FMath::Max(
			0.0f, RegenerativeArmorBefore - RegenerativeArmorAfter);
	}
}

bool UTerDamageReceiverComponent::ApplyMonsterArmorDamage(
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

void UTerDamageReceiverComponent::ApplyPerfectGuardCounter(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData) const
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	AActor* SourceActor = EffectContext.GetEffectCauser();
	if (!SourceActor)
	{
		SourceActor = EffectContext.GetOriginalInstigator();
	}
	AActor* Owner = GetOwner();
	if (!AbilitySystem || !SourceActor || SourceActor == Owner)
	{
		return;
	}

	FGameplayEventData EventData;
	EventData.EventTag = TerCombatGameplayTags::Event_PerfectGuard;
	EventData.Instigator = Owner;
	EventData.Target = SourceActor;
	EventData.EventMagnitude = PerfectGuardPoiseDamage;
	UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(
		SourceActor, TerCombatGameplayTags::Event_PerfectGuard, EventData);

	ITerDamageable* Damageable = Cast<ITerDamageable>(SourceActor);
	if (!Damageable || PerfectGuardPoiseDamage <= 0.0f)
	{
		return;
	}

	FGameplayEffectContextHandle CounterEffectContext = AbilitySystem->MakeEffectContext();
	CounterEffectContext.AddSourceObject(Owner);
	if (FTerGameplayEffectContext* MutableContext = FTerGameplayEffectContext::Extract(CounterEffectContext))
	{
		FTerCombatHitData CounterCombatHitData;
		CounterCombatHitData.SetHitId(CombatHitData.GetHitId());
		CounterCombatHitData.SetAttackDirection(-CombatHitData.GetAttackDirection());
		CounterCombatHitData.SetCanBeGuarded(false);
		MutableContext->SetCombatHitData(CounterCombatHitData);
		if (const FHitResult* HitResult = EffectContext.GetHitResult())
		{
			MutableContext->AddHitResult(*HitResult, true);
		}
	}
	const FGameplayEffectSpecHandle PoiseSpec = AbilitySystem->MakeOutgoingSpec(
		UTerGE_PoiseDamage::StaticClass(), 1.0f, CounterEffectContext);
	if (!PoiseSpec.IsValid())
	{
		return;
	}
	PoiseSpec.Data->SetSetByCallerMagnitude(
		TerCombatGameplayTags::Data_PoiseDamage, PerfectGuardPoiseDamage);

	FTerCombatHitRequest CounterRequest;
	CounterRequest.PoiseDamageSpec = PoiseSpec;
	Damageable->ReceiveCombatHit(CounterRequest);
}
