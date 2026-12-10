#include "Combat/Component/TerPlayerDamageReceiverComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Engine/World.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerBulletReflectComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Player/TerPlayerTags.h"
#include "GameFramework/Actor.h"
#include "Combat/Component/TerGuardEffectComponent.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "TransformMotion/TerPresentationActor.h"

void UTerPlayerDamageReceiverComponent::UninitializeFromAbilitySystem()
{
	DroneParryChain.Reset();
	Super::UninitializeFromAbilitySystem();
}

bool UTerPlayerDamageReceiverComponent::ResolveHitEffectTransform(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution, FTransform& OutTransform) const
{
	const AActor* Owner = GetOwner();
	if (!Owner) return false;
	const bool bGuard = Resolution.DefenseResult == ETerDamageDefenseResult::Guarded
		|| Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard;
	if (bGuard)
	{
		const auto* Presentation = Owner->FindComponentByClass<UTerWeaponPresentationComponent>();
		const auto* Weapon = Presentation ? Presentation->GetActionPresentedActor() : nullptr;
		const auto* Guard = Weapon ? Weapon->FindComponentByClass<UTerGuardEffectComponent>() : nullptr;
		if (!Guard) return false;
		OutTransform = FTransform(Hit.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER,
			-Owner->GetActorForwardVector()).Rotation(), Guard->GetComponentLocation());
		return true;
	}
	return false;
}

bool UTerPlayerDamageReceiverComponent::ResolveCombatHit(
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

	const UTerPlayerCombatComponent* Combat = Owner->FindComponentByClass<UTerPlayerCombatComponent>();
	if (Combat && Combat->IsHeavyReacting())
	{
		return true;
	}
	// 연출 처형 중에는 남은 위협에 맞아 연출이 끊기지 않게 피해를 받지 않는다.
	if (AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Execution))
	{
		return true;
	}
	// 시네마틱 같은 연출 중에는 피격을 받아들이되 피해·리액션·방어 판정을 남기지 않는다.
	if (AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Invulnerable))
	{
		return true;
	}
#if !UE_BUILD_SHIPPING
	// Accept the hit without mutating attributes or publishing defensive/reaction side effects.
	if (Combat && Combat->GetCheatMode() == 2)
	{
		return true;
	}
#endif
	if (Combat && Combat->IsDodgeInvulnerable())
	{
		FTerDamageResolution Resolution;
		Resolution.DefenseResult = ETerDamageDefenseResult::Dodged;
		NotifyCombatResolved(EffectContext, CombatHitData, Resolution, true, &Request);
		return true;
	}

	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	const bool bHasRegenerativeArmor = AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const bool bInGuardArc = CombatHitData.CanBeGuarded()
		&& IsHitInGuardArc(EffectContext, CombatHitData, Request.bUseAttackOriginForGuard);
	// Rifle Walker 총격의 가드 보정과 드론의 연속 패링은 각각 유지한다.
	static const FName RifleShotHitId(TEXT("RifleShot"));
	const bool bHasGuardState = AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Guarding);
	const bool bRifleShot = CombatHitData.GetHitId() == RifleShotHitId;
	const auto* PlayerDebug = bHasGuardState && bRifleShot
		? Owner->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	const bool bAutoPerfectGuardRifleShot = bHasGuardState && bRifleShot
		&& (!PlayerDebug || PlayerDebug->bAlwaysPerfectGuardRangedAttacks);
	const auto* PlayerASC = Cast<UTerPlayerAbilitySystemComponent>(AbilitySystem);
	const bool bGuardHeld = PlayerASC && PlayerASC->IsGuardInputHeld();
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bDroneParry = Request.DroneParryAttack && DroneParryChain.CanContinue(
		*Request.DroneParryAttack, Owner, Now, bGuardHeld, PlayerASC ? PlayerASC->GetGuardInputSerial() : 0);
	const bool bSameParryPress = Request.HeldParryAttack && PlayerASC
		&& Request.HeldParryAttack->Defender.Get() == Owner
		&& Request.HeldParryAttack->GuardInputSerial == PlayerASC->GetGuardInputSerial();
	const bool bPerfectGuard = !CombatHitData.IsNormalGuardOnly() && (bSameParryPress
		? bGuardHeld && CombatHitData.CanBeGuarded() && !Request.HeldParryAttack->bRequiresNewPress
		: bInGuardArc
		&& (AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard)
			|| bAutoPerfectGuardRifleShot || bDroneParry));
	// 퍼펙트 가드 전용 공격은 일반 가드로 막히지 않는다.
	const bool bGuarding = bInGuardArc && (bPerfectGuard || (bHasGuardState && !CombatHitData.IsPerfectGuardOnly()));

	FTerDamageResolution Resolution;
	Resolution.bHadRegenerativeArmor = bHasRegenerativeArmor && AbilitySystem->GetNumericAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) > 0.0f;
	const float IncomingPoiseDamage = bHasPoiseSpec
		? Request.PoiseDamageSpec.Data->GetSetByCallerMagnitude(TerCombatGameplayTags::Data_PoiseDamage, false, 0.0f)
		: 0.0f;
	Resolution.IncomingPoiseDamage = FMath::IsFinite(IncomingPoiseDamage)
		? FMath::Max(0.0f, IncomingPoiseDamage) : 0.0f;
	if (bPerfectGuard)
	{
		Resolution.DefenseResult = ETerDamageDefenseResult::PerfectGuard;
		if (Request.HeldParryAttack && bGuardHeld)
		{
			Request.HeldParryAttack->Defender = Owner;
			Request.HeldParryAttack->GuardInputSerial = PlayerASC->GetGuardInputSerial();
			Request.HeldParryAttack->bRequiresNewPress = false;
		}
		if (Request.DroneParryAttack && bGuardHeld)
		{
			DroneParryChain.Record(*Request.DroneParryAttack, Owner, Now, Request.DroneBulletInterval);
		}
		ApplyPerfectGuardCounter(EffectContext, CombatHitData);
		// 총알 반사 스킬: 쏜 쪽이 반사 가능한 탄 정보를 넘겼으면 되돌려 보낸다. 쏜 쪽은 이 표시를 보고 튕김 연출을 생략한다.
		const ATerCharacter* Defender = Cast<ATerCharacter>(Owner);
		UTerBulletReflectComponent* Reflect = Defender ? Defender->GetBulletReflectComponent() : nullptr;
		const FHitResult* GuardHit = EffectContext.GetHitResult();
		if (Request.ReflectableShot.IsSet() && Reflect && GuardHit)
		{
			Resolution.bShotReflected = Reflect->TryReflect(Request.ReflectableShot.GetValue(), *GuardHit);
		}
		NotifyCombatResolved(EffectContext, CombatHitData, Resolution, true, &Request);
		return true;
	}

	const float FinalDamage = FMath::IsFinite(IncomingDamage)
		? FMath::Max(0.0f, IncomingDamage)
		: 0.0f;
	bool bSuppressPoiseDamage = false;
	float HealthDamageToApply = 0.0f;
	float RegenerativeArmorDamageToApply = 0.0f;
	if (bGuarding)
	{
		bSuppressPoiseDamage = true;
		Resolution.DefenseResult = ETerDamageDefenseResult::Guarded;
		const float GuardedDamage = FinalDamage * FMath::Clamp(GuardedDamageRatio, 0.0f, 1.0f);
		if (Resolution.bHadRegenerativeArmor)
		{
			RegenerativeArmorDamageToApply = GuardedDamage;
		}
		else
		{
			HealthDamageToApply = GuardedDamage;
		}
	}
	else if (bHasRegenerativeArmor)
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

#if !UE_BUILD_SHIPPING
	if (Combat && Combat->GetCheatMode() == 1)
	{
		HealthDamageToApply = 0.0f;
	}
#endif
	ApplyResolvedAttributeDamage(
		FMath::FloorToFloat(HealthDamageToApply),
		FMath::FloorToFloat(RegenerativeArmorDamageToApply),
		Resolution);

	if (!bSuppressPoiseDamage && bHasPoiseSpec)
	{
		if (UTerPoiseComponent* Poise = GetPoiseComponent())
		{
			const FTerPoiseDamageResult PoiseResult = Poise->ApplyPoiseDamage(
				Request.PoiseDamageSpec, false);
			Resolution.PoiseDamage = PoiseResult.AppliedDamage;
			Resolution.bPoiseBroken = PoiseResult.bBroken;
			Resolution.PoiseBreakOverflow = PoiseResult.BreakOverflow;
		}
	}

	if (!bGuarding && (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f
		|| Resolution.PoiseDamage > 0.0f)) DroneParryChain.Reset();

	Resolution.bKilled = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute()) <= 0.0f;
	NotifyCombatResolved(EffectContext, CombatHitData, Resolution, true, &Request);
	return true;
}

void UTerPlayerDamageReceiverComponent::ApplyResolvedAttributeDamage(
	const float HealthDamage,
	const float RegenerativeArmorDamage,
	FTerDamageResolution& OutResolution) const
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || (HealthDamage <= 0.0f && RegenerativeArmorDamage <= 0.0f))
	{
		return;
	}

	const float HealthBefore = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute());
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
#if !UE_BUILD_SHIPPING
		const UTerPlayerCombatComponent* Combat = GetOwner()->FindComponentByClass<UTerPlayerCombatComponent>();
		if (Combat && Combat->HasInfiniteShield())
		{
			// Report absorbed damage without draining/refilling or firing break/restore events.
			OutResolution.HealthDamage = FMath::Max(0.0f, HealthBefore - AbilitySystem->GetNumericAttribute(
				UTerCharacterAttributeSet::GetHealthAttribute()));
			OutResolution.RegenerativeArmorDamage = FMath::Min(RegenerativeArmorBefore, RegenerativeArmorDamage);
			return;
		}
#endif
		AbilitySystem->ApplyModToAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
			EGameplayModOp::Additive,
			-FMath::Max(0.0f, RegenerativeArmorDamage));
	}

	const float HealthAfter = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute());
	OutResolution.HealthDamage = FMath::Max(0.0f, HealthBefore - HealthAfter);
	if (bHasRegenerativeArmor)
	{
		const float RegenerativeArmorAfter = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		OutResolution.RegenerativeArmorDamage = FMath::Max(
			0.0f, RegenerativeArmorBefore - RegenerativeArmorAfter);
	}
}

void UTerPlayerDamageReceiverComponent::ApplyPerfectGuardCounter(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData) const
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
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
		CounterCombatHitData.SetHitId(TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName());
		CounterCombatHitData.SetAttackDirection(-CombatHitData.GetAttackDirection());
		CounterCombatHitData.SetCanBeGuarded(false);
		CounterCombatHitData.SetReactionStage(PerfectGuardReactionStage);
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
