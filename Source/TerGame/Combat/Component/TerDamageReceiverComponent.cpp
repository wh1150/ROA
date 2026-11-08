#include "Combat/Component/TerDamageReceiverComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Data/TerHitEffectProfile.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "NiagaraFunctionLibrary.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerBurstEvents.h"
#include "Player/Event/TerPlayerEventTags.h"

UTerDamageReceiverComponent::UTerDamageReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerDamageReceiverComponent::InitializeWithAbilitySystem(
	UAbilitySystemComponent* InAbilitySystemComponent)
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
	}
}

void UTerDamageReceiverComponent::UninitializeFromAbilitySystem()
{
	if (UTerCharacterAttributeSet* Attributes = CharacterAttributes.Get())
	{
		if (IncomingDamageDelegateHandle.IsValid())
		{
			Attributes->GetIncomingDamageDelegate().Remove(IncomingDamageDelegateHandle);
		}
	}
	IncomingDamageDelegateHandle.Reset();
	PendingDamageExecutions.Reset();
	AbilitySystemComponent.Reset();
	CharacterAttributes.Reset();
	PoiseComponent.Reset();
	CombatComponent.Reset();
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

	if (Request.bArmorOnly)
	{
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Request.ArmorHitContext);
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		return Context && HitData && Request.SwingTargetState.IsValid()
			&& Request.SwingTargetState->bHasArmorDamage
			&& ResolveArmorOnlyHit(Request, *Context, *HitData);
	}

	const bool bHasDamageSpec = Request.DamageSpec.IsValid()
		&& Request.DamageSpec.Data->Def
		&& Request.DamageSpec.Data->Def->IsA<UTerGE_Damage>();
	const bool bHasPoiseSpec = Request.PoiseDamageSpec.IsValid()
		&& Request.PoiseDamageSpec.Data->Def
		&& Request.PoiseDamageSpec.Data->Def->IsA<UTerGE_PoiseDamage>();
	if (!bHasDamageSpec && !bHasPoiseSpec)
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

void UTerDamageReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

bool UTerDamageReceiverComponent::IsSourceInGuardArc(
	const FTerGameplayEffectContext& EffectContext) const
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
	return !ToSource.IsNearlyZero()
		&& FVector::DotProduct(Owner->GetActorForwardVector(), ToSource) >= 0.0f;
}

void UTerDamageReceiverComponent::ApplyHealthDamage(
	const float HealthDamage,
	FTerDamageResolution& OutResolution) const
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || HealthDamage <= 0.0f)
	{
		return;
	}

	const float HealthBefore = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute());
	AbilitySystem->ApplyModToAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute(),
		EGameplayModOp::Additive,
		-FMath::Max(0.0f, HealthDamage));
	const float HealthAfter = AbilitySystem->GetNumericAttribute(
		UTerCharacterAttributeSet::GetHealthAttribute());
	OutResolution.HealthDamage = FMath::Max(0.0f, HealthBefore - HealthAfter);
}

void UTerDamageReceiverComponent::NotifyCombatResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution,
	const bool bSendPlayerGameplayEvents, const FTerCombatHitRequest* VFXRequest) const
{
	const FGameplayTag AttackTag = CombatHitData.AttackTag.IsValid()
		? CombatHitData.AttackTag : FGameplayTag::RequestGameplayTag(CombatHitData.GetHitId(), false);
	UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	UAbilitySystemComponent* TargetASC = GetInitializedAbilitySystem();
	FGameplayEventData Event;
	FGameplayEventData BurstEvent;
	int32 BurstNumber = 0;
	if (bSendPlayerGameplayEvents)
	{
		// Snapshot the resolved hit before reactions/delegates can change equipment, tags or actors.
		Event.Instigator = SourceASC && SourceASC->GetAvatarActor()
			? SourceASC->GetAvatarActor() : EffectContext.GetOriginalInstigator();
		Event.Target = GetOwner();
		Event.ContextHandle = FGameplayEffectContextHandle(EffectContext.Duplicate());
		if (const FHitResult* Hit = EffectContext.GetHitResult())
		{
			Event.TargetData.Add(new FGameplayAbilityTargetData_SingleTargetHit(*Hit));
		}
		if (SourceASC)
		{
			SourceASC->GetOwnedGameplayTags(Event.InstigatorTags);
		}
		if (TargetASC)
		{
			TargetASC->GetOwnedGameplayTags(Event.TargetTags);
		}
		if (AttackTag.IsValid())
		{
			Event.InstigatorTags.AddTag(AttackTag);
		}
		FGameplayTag AttackTypeTag = TerPlayerEventTags::AttackType_Weak;
		if (CombatHitData.AttackType == ETerAttackType::Burst)
		{
			AttackTypeTag = TerPlayerEventTags::AttackType_Burst;
		}
		else if (CombatHitData.AttackType == ETerAttackType::Strong)
		{
			AttackTypeTag = TerPlayerEventTags::AttackType_Strong;
		}
		Event.InstigatorTags.AddTag(AttackTypeTag);
		Event.EventMagnitude = Resolution.HealthDamage;
		Event.OptionalObject = EffectContext.GetSourceObject();
		BurstNumber = CombatHitData.AttackType == ETerAttackType::Burst
			? TerPlayerBurstEvents::GetNumber(AttackTag) : 0;
		if (BurstNumber > 0 && Resolution.DefenseResult != ETerDamageDefenseResult::Dodged)
		{
			BurstEvent = Event;
			BurstEvent.EventMagnitude = BurstNumber;
			auto* Details = new FTerPlayerBurstEventData();
			Details->HealthDamage = Resolution.HealthDamage;
			BurstEvent.TargetData.Add(Details);
		}
	}

	if (!Resolution.bArmorOnly)
	{
		PlayHitVFX(EffectContext, CombatHitData, Resolution, VFXRequest);
	}
	OnCombatResolved.Broadcast(EffectContext, CombatHitData, Resolution);
	if (UTerCombatComponent* Combat = CombatComponent.Get())
	{
		Combat->HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	}
	if (bSendPlayerGameplayEvents)
	{
		if (Resolution.DefenseResult != ETerDamageDefenseResult::Dodged)
		{
			AActor* SourceOwner = SourceASC ? SourceASC->GetOwnerActor() : nullptr;
			UTerPlayerEventLibrary::SendPlayerGameplayEvent(SourceOwner, TerPlayerEventTags::Attack_Hit, Event);
			if (Resolution.bKilled && Resolution.HealthDamage > 0.0f)
				UTerPlayerEventLibrary::SendPlayerGameplayEvent(SourceOwner, TerPlayerEventTags::Kill, Event);
			if (BurstNumber > 0)
			{
				UTerPlayerEventLibrary::SendPlayerGameplayEvent(SourceOwner,
					TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Hit, BurstNumber), BurstEvent);
				if (Resolution.bKilled && Resolution.HealthDamage > 0.0f)
					UTerPlayerEventLibrary::SendPlayerGameplayEvent(SourceOwner,
						TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Kill, BurstNumber), BurstEvent);
			}
		}
		AActor* TargetOwner = TargetASC ? TargetASC->GetOwnerActor() : nullptr;
		if (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f)
			UTerPlayerEventLibrary::SendPlayerGameplayEvent(TargetOwner, TerPlayerEventTags::Damaged, Event);
		if (Resolution.bPoiseBroken)
		{
			FGameplayEventData PoiseEvent = Event;
			PoiseEvent.EventMagnitude = Resolution.PoiseDamage;
			UTerPlayerEventLibrary::SendPlayerGameplayEvent(TargetOwner, TerPlayerEventTags::PoiseBroken, PoiseEvent);
		}
		if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded || Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
		{
			FGameplayEventData GuardEvent = Event;
			GuardEvent.Instigator = Event.Target;
			GuardEvent.Target = Event.Instigator;
			Swap(GuardEvent.InstigatorTags, GuardEvent.TargetTags);
			UTerPlayerEventLibrary::SendPlayerGameplayEvent(TargetOwner,
				Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard ? TerPlayerEventTags::Guard_Perfect.GetTag() : TerPlayerEventTags::Guard_Blocked.GetTag(), GuardEvent);
		}
	}
	NotifyAttackResolved(EffectContext, CombatHitData, Resolution);
}

void UTerDamageReceiverComponent::PlayHitVFX(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution,
	const FTerCombatHitRequest* VFXRequest) const
{
	UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	const FGameplayTag AttackTag = CombatHitData.AttackTag.IsValid()
		? CombatHitData.AttackTag : FGameplayTag::RequestGameplayTag(CombatHitData.GetHitId(), false);
	UTerHitVFXComponent* ReceiveVFX = UTerHitVFXComponent::Find(GetOwner(), ETerHitVFXRole::Receive);
	const UTerHitEffectProfile* ReceivedProfile = Resolution.ArmorHitVFXProfile
		? Resolution.ArmorHitVFXProfile.Get() : HitVFXProfile.Get();
	bool bReceivedVFXHandled = !Resolution.ArmorHitVFXProfile &&
		((VFXRequest && VFXRequest->HitVFX.Mode == ETerHitVFXMode::InlineOverride) ||
		(ReceiveVFX && ReceiveVFX->IsConfigured(VFXRequest ? VFXRequest->HitVFX : FTerHitVFXRequest())));
	if (VFXRequest && Resolution.DefenseResult != ETerDamageDefenseResult::Dodged)
	{
		if (const FHitResult* Hit = EffectContext.GetHitResult())
		{
			AActor* Source = SourceASC ? SourceASC->GetAvatarActor() : EffectContext.GetOriginalInstigator();
			const FVector Direction = CombatHitData.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -Hit->ImpactNormal);
			const FTransform ImpactTransform(Direction.Rotation(), Hit->ImpactPoint);
			if (!VFXRequest->bArmorOnly)
			{
				if (UTerHitVFXComponent* AttackVFX = UTerHitVFXComponent::Find(VFXRequest->AttackVFXActor, ETerHitVFXRole::Attack))
				{
					AttackVFX->PlayHitVFX(VFXRequest->HitVFX, Source, *Hit, ImpactTransform);
				}
			}
			const FTerHitVFXSettings* ReceivedEffect = ReceivedProfile
				? ReceivedProfile->FindEffect(VFXRequest->HitVFX.EffectTag) : nullptr;
			if (ReceivedEffect || (ReceiveVFX && !Resolution.ArmorHitVFXProfile))
			{
				FTransform ReceiveTransform = ImpactTransform;
				ResolveHitEffectTransform(EffectContext, CombatHitData, Resolution, ReceiveTransform);
				if (ReceivedEffect)
				{
					UTerHitVFXComponent::PlayEffect(*ReceivedEffect, Source, *Hit, ReceiveTransform);
					bReceivedVFXHandled = true;
				}
				else
				{
					bReceivedVFXHandled = ReceiveVFX->PlayHitVFX(VFXRequest->HitVFX, Source, *Hit, ReceiveTransform);
				}
			}
		}
	}
	if (!bReceivedVFXHandled && ReceivedProfile && Resolution.DefenseResult != ETerDamageDefenseResult::Dodged)
	{
		const FHitResult* HitResult = EffectContext.GetHitResult();
		UNiagaraSystem* TaggedEffect = ReceivedProfile->GetTaggedEffect(AttackTag);
		UNiagaraSystem* Effect = TaggedEffect ? TaggedEffect : ReceivedProfile->GetEffect(CombatHitData.AttackType);
		if (HitResult && Effect)
		{
			// Tagged impacts retain their authored size; tier scales apply to the fallback effects.
			const FVector EffectScale(TaggedEffect ? 1.0f : ReceivedProfile->GetEffectScale(CombatHitData.AttackType));
			const FVector ImpactNormal = HitResult->ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER,
				-CombatHitData.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));
			const FVector EffectLocation = HitResult->ImpactPoint + ImpactNormal * 2.0f;
			FTransform ResolvedTransform;
			if (ResolveHitEffectTransform(EffectContext, CombatHitData, Resolution, ResolvedTransform))
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect,
					ResolvedTransform.GetLocation(), ResolvedTransform.Rotator(), EffectScale);
			}
			else if (TaggedEffect)
			{
				const FVector Direction = CombatHitData.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -ImpactNormal);
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect, EffectLocation, Direction.Rotation(), EffectScale);
			}
			else if (UPrimitiveComponent* HitComponent = HitResult->GetComponent())
			{
				// Local-space surface marks follow the hit part; world-space sparks stay free.
				UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, HitComponent, HitResult->BoneName,
					EffectLocation, ImpactNormal.Rotation(), EffectScale, EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::None);
			}
			else
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect,
					EffectLocation, ImpactNormal.Rotation(), EffectScale);
			}
		}
	}
}

void UTerDamageReceiverComponent::NotifyAttackResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution) const
{
	const UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	AActor* SourceAvatar = SourceASC ? SourceASC->GetAvatarActor() : nullptr;
	if (!IsValid(SourceAvatar) || SourceAvatar->IsActorBeingDestroyed())
	{
		return;
	}

	if (UTerCombatComponent* SourceCombat = SourceAvatar->FindComponentByClass<UTerCombatComponent>())
	{
		SourceCombat->HandleAttackResolved(EffectContext, CombatHitData, Resolution);
	}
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
		&Request.KnockbackSpec
	};
	for (const FGameplayEffectSpecHandle* Spec : Specs)
	{
		if (Spec->IsValid())
		{
			if (const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Spec->Data->GetContext()))
			{
				return Context;
			}
		}
	}
	return FTerGameplayEffectContext::Extract(Request.ArmorHitContext);
}
