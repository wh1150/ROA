#include "Combat/Component/TerCombatComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

namespace TerCombatComponentPrivate
{
	struct FReactionRules
	{
		int32 Priority;
		bool bAllowRestart;
	};

	// Shared by hit selection and interruption. R4 replaces only the Poise size entries.
	static FReactionRules GetReactionRules(const ETerCombatReaction Reaction)
	{
		switch (Reaction)
		{
		case ETerCombatReaction::Death: return { 6, false }; // EnterDeath uses a separate path.
		case ETerCombatReaction::ArmorDepleted: return { 5, true };
		case ETerCombatReaction::GuardBroken: return { 4, true };
		case ETerCombatReaction::PoiseBrokenLarge: return { 3, false };
		case ETerCombatReaction::PoiseBrokenMiddle: return { 2, false };
		case ETerCombatReaction::PoiseBrokenSmall:
		case ETerCombatReaction::HitWeak:
		case ETerCombatReaction::HitStrong: return { 1, false };
		case ETerCombatReaction::GuardHit:
		case ETerCombatReaction::PerfectGuard: return { 0, false };
		default: return { -1, false };
		}
	}
}

UTerCombatComponent::UTerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCombatComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	PoiseComponent = GetOwner() ? GetOwner()->FindComponentByClass<UTerPoiseComponent>() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearOwnedStateTags();
	}
}

void UTerCombatComponent::UninitializeFromAbilitySystem()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->CancelHitStop(GetOwner());
		}
	}
	StopReactionAnimation();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		if (GetOwner() && GetOwner()->HasAuthority() && AbilitySystem->GetAvatarActor() == GetOwner())
		{
			ClearOwnedStateTags();
		}
	}

	AbilitySystemComponent.Reset();
	PoiseComponent.Reset();
	StateWindows.Reset();
	ReactionMontageOverrides.Reset();
	ActiveReaction = ETerCombatReaction::None;
	ActiveGuardReaction = ETerCombatReaction::None;
	bDead = false;
}

void UTerCombatComponent::HandleDamageResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || bDead)
	{
		return;
	}

	if (Resolution.DefenseResult != ETerDamageDefenseResult::None)
	{
		BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
	}

	if (Resolution.bKilled)
	{
		EnterDeath(CombatHitData.GetAttackDirection());
	}
	else
	{
		const ETerCombatReaction Reaction = ResolveHitReaction(CombatHitData, Resolution);

		if (Reaction != ETerCombatReaction::None)
		{
			const FTerCombatReactionMontages* OneShotMontages = Reaction == ETerCombatReaction::ArmorDepleted && Resolution.bHasArmorDepletedReactionMontages ? &Resolution.ArmorDepletedReactionMontages : nullptr;
			BeginReaction(Reaction, CombatHitData.GetAttackDirection(), OneShotMontages);
		}
		else if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
		{
			BeginGuardReaction(ETerCombatReaction::PerfectGuard, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage);
		}
		else if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded)
		{
			BeginGuardReaction(ETerCombatReaction::GuardHit, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage);
		}
	}

	if (Resolution.DefenseResult == ETerDamageDefenseResult::None
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
		{
			const UAbilitySystemComponent* SourceAbilitySystem = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
			AActor* Attacker = SourceAbilitySystem
				? SourceAbilitySystem->GetAvatarActor()
				: EffectContext.GetOriginalInstigator();
			TimeControl->RequestHitStop(Attacker, GetOwner(), HitStopDuration, Resolution.PoiseDamage);
		}
	}
}

void UTerCombatComponent::SetReactionMontageOverride(const ETerCombatReaction Reaction, UAnimMontage* Montage)
{
	if (Montage)
	{
		ReactionMontageOverrides.Add(Reaction, Montage);
	}
	else
	{
		ReactionMontageOverrides.Remove(Reaction);
	}
}

void UTerCombatComponent::ClearReactionMontageOverrides()
{
	ReactionMontageOverrides.Reset();
}

bool UTerCombatComponent::IsHarmlessStaggerActive() const
{
	return GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(HarmlessStaggerTimerHandle);
}

bool UTerCombatComponent::PlayHarmlessStagger(const FVector& AttackDirection, float Duration)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() || IsDead() || IsReacting() || Duration <= 0.0f)
	{
		return false;
	}
	BeginReaction(ETerCombatReaction::PoiseBrokenSmall, AttackDirection);
	if (ActiveReaction != ETerCombatReaction::PoiseBrokenSmall) return false;
	const uint64 AnimationSerial = ReactionAnimationSerial;
	GetWorld()->GetTimerManager().SetTimer(HarmlessStaggerTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this, AnimationSerial]()
		{
			if (AnimationSerial == ReactionAnimationSerial) FinishReaction();
		}), Duration, false);
	return true;
}

FGuid UTerCombatComponent::AddStateWindow(const FGameplayTag StateTag)
{
	if (!StateTag.IsValid() || !AbilitySystemComponent.IsValid() || bDead)
	{
		return FGuid();
	}

	const FGuid Handle = FGuid::NewGuid();
	StateWindows.Add(Handle, StateTag);
	RefreshStateWindowTag(StateTag);
	return Handle;
}

void UTerCombatComponent::RemoveStateWindow(const FGuid& Handle)
{
	FGameplayTag StateTag;
	if (StateWindows.RemoveAndCopyValue(Handle, StateTag))
	{
		RefreshStateWindowTag(StateTag);
	}
}

void UTerCombatComponent::ClearStateWindows(const FGameplayTag StateTag)
{
	TArray<FGameplayTag> ClearedTags;
	for (auto It = StateWindows.CreateIterator(); It; ++It)
	{
		if (!StateTag.IsValid() || It.Value() == StateTag)
		{
			ClearedTags.AddUnique(It.Value());
			It.RemoveCurrent();
		}
	}
	for (const FGameplayTag& ClearedTag : ClearedTags)
	{
		RefreshStateWindowTag(ClearedTag);
	}
}

void UTerCombatComponent::StopGuardReaction()
{
	if (ActiveGuardReaction == ETerCombatReaction::None)
	{
		return;
	}

	StopReactionAnimation();
	FinishGuardReaction();
}

bool UTerCombatComponent::IsStaggerReaction(const ETerCombatReaction Reaction)
{
	return Reaction == ETerCombatReaction::GuardBroken
		|| Reaction == ETerCombatReaction::PoiseBrokenSmall
		|| Reaction == ETerCombatReaction::PoiseBrokenMiddle
		|| Reaction == ETerCombatReaction::PoiseBrokenLarge
		|| Reaction == ETerCombatReaction::ArmorDepleted;
}

ETerCombatReaction UTerCombatComponent::ResolvePoiseBreakReaction(const float PoiseBreakOverflow) const
{
	if (PoiseBreakOverflow >= PoiseBreakLargeOverflow)
	{
		return ETerCombatReaction::PoiseBrokenLarge;
	}
	return PoiseBreakOverflow >= PoiseBreakMiddleOverflow
		? ETerCombatReaction::PoiseBrokenMiddle
		: ETerCombatReaction::PoiseBrokenSmall;
}

void UTerCombatComponent::FinishReaction()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
	if (bDead || ActiveReaction == ETerCombatReaction::None)
	{
		return;
	}

	const ETerCombatReaction FinishedReaction = ActiveReaction;
	StopReactionAnimation();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	}
	ActiveReaction = ETerCombatReaction::None;
	OnReactionFinished.Broadcast(FinishedReaction);
}

void UTerCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

ETerCombatReaction UTerCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const
{
	const ETerCombatReaction Candidates[] =
	{
		Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken ? ETerCombatReaction::GuardBroken : ETerCombatReaction::None,
		Resolution.bShouldReactToArmorDepletion ? ETerCombatReaction::ArmorDepleted : ETerCombatReaction::None,
		Resolution.bPoiseBroken ? ResolvePoiseBreakReaction(Resolution.PoiseBreakOverflow) : ETerCombatReaction::None
	};
	ETerCombatReaction Selected = ETerCombatReaction::None;
	for (const ETerCombatReaction Candidate : Candidates)
	{
		if (TerCombatComponentPrivate::GetReactionRules(Candidate).Priority > TerCombatComponentPrivate::GetReactionRules(Selected).Priority)
		{
			Selected = Candidate;
		}
	}
	return Selected;
}

UAnimMontage* UTerCombatComponent::ResolveReactionMontage(ETerCombatReaction Reaction, const FVector& AttackDirection) const
{
	const TObjectPtr<UAnimMontage>* OverrideMontage = ReactionMontageOverrides.Find(Reaction);
	const FTerCombatReactionMontages* Montages = ReactionMontages.Find(Reaction);
	if (!Montages && Reaction == ETerCombatReaction::PoiseBrokenLarge)
	{
		Montages = ReactionMontages.Find(ETerCombatReaction::PoiseBrokenMiddle);
	}
	if (!Montages && (Reaction == ETerCombatReaction::PoiseBrokenLarge || Reaction == ETerCombatReaction::PoiseBrokenMiddle))
	{
		Montages = ReactionMontages.Find(ETerCombatReaction::PoiseBrokenSmall);
	}
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	return OverrideMontage ? OverrideMontage->Get() : Montages ? Montages->Resolve(Character, AttackDirection) : nullptr;
}

bool UTerCombatComponent::BeginReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || Reaction == ETerCombatReaction::None || Reaction == ETerCombatReaction::Death)
	{
		return false;
	}

	const TerCombatComponentPrivate::FReactionRules IncomingRules = TerCombatComponentPrivate::GetReactionRules(Reaction);
	const int32 ActivePriority = TerCombatComponentPrivate::GetReactionRules(
		IsHarmlessStaggerActive() ? ETerCombatReaction::GuardHit : ActiveReaction).Priority;
	if (ActiveReaction != ETerCombatReaction::None
		&& IncomingRules.Priority <= ActivePriority
		&& !(IncomingRules.Priority == ActivePriority && IncomingRules.bAllowRestart && Reaction == ActiveReaction))
	{
		return false;
	}
	if (ActiveReaction != ETerCombatReaction::None)
	{
		FinishReaction();
		// A synchronous finish subscriber may have started another reaction or detached the ASC.
		if (bDead || ActiveReaction != ETerCombatReaction::None || AbilitySystemComponent.Get() != AbilitySystem)
		{
			return false;
		}
	}

	ClearGuardReaction();
	ClearStateWindows();
	ActiveReaction = Reaction;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 1);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, IsStaggered() ? 1 : 0);
	const uint64 BeforeCancelSerial = ReactionAnimationSerial;
	AbilitySystem->CancelAbilities();
	if (bDead || ActiveReaction != Reaction || ReactionAnimationSerial != BeforeCancelSerial
		|| AbilitySystemComponent.Get() != AbilitySystem)
	{
		return false;
	}
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	const bool bPlaying = PlayReactionAnimation(Reaction, AttackDirection, OneShotMontages);
	const uint64 StartedAnimationSerial = ReactionAnimationSerial;
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
	// Without a montage nothing ends the reaction, which would leave State_Reacting on the owner.
	if (!bPlaying && bFinishReactionWithoutMontage && ActiveReaction == Reaction && ReactionAnimationSerial == StartedAnimationSerial)
	{
		UE_LOG(LogTer, Warning, TEXT("'%s' has no playable montage for reaction %s; finishing it immediately."),
			*GetNameSafe(GetOwner()), *UEnum::GetValueAsString(Reaction));
		FinishReaction();
	}
	return true;
}

void UTerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		TimeControl->CancelHitStop(GetOwner());
	}

	ClearGuardReaction();
	ClearStateWindows();
	bDead = true;
	ActiveReaction = ETerCombatReaction::Death;
	StopReactionAnimation();
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCharacterMovement()->DisableMovement();
	}
	// 시체는 남기되 이동 차단과 공격 판정 대상에서 제외한다.
	GetOwner()->SetActorEnableCollision(false);
	PlayReactionAnimation(ETerCombatReaction::Death, AttackDirection);
	OnReactionRequested.Broadcast(ETerCombatReaction::Death, AttackDirection);
}

bool UTerCombatComponent::PlayReactionAnimation(const ETerCombatReaction Reaction, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = OneShotMontages ? OneShotMontages->Resolve(Character, AttackDirection) : nullptr;
	if (!Montage)
	{
		Montage = ResolveReactionMontage(Reaction, AttackDirection);
	}
	if (!AnimInstance || !Montage)
	{
		return false;
	}

	StopReactionAnimation();
	if (AnimInstance->Montage_Play(Montage) <= 0.0f)
	{
		return false;
	}
	if (Reaction == ETerCombatReaction::Death)
	{
		// 사망 자세를 유지하도록 이 재생 인스턴스만 마지막 프레임에서 멈춘다.
		if (FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Montage))
		{
			MontageInstance->bEnableAutoBlendOut = false;
		}
	}

	ReactionAnimInstance = AnimInstance;
	ActiveReactionMontage = Montage;
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleReactionMontageEnded, ReactionAnimationSerial);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
	return true;
}

void UTerCombatComponent::StopReactionAnimation()
{
	++ReactionAnimationSerial;
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	UAnimMontage* Montage = ActiveReactionMontage;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(0.1f, Montage);
	}
}

void UTerCombatComponent::HandleReactionMontageEnded(UAnimMontage* Montage, const bool bInterrupted, const uint64 AnimationSerial)
{
	if (AnimationSerial != ReactionAnimationSerial || Montage != ActiveReactionMontage)
	{
		return;
	}
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	if (ActiveGuardReaction != ETerCombatReaction::None)
	{
		FinishGuardReaction();
	}
	else if (!bDead)
	{
		FinishReaction();
	}
}

void UTerCombatComponent::SetGuardReactionPlayRate(const float PlayRate)
{
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	if (AnimInstance && ActiveReactionMontage && ActiveGuardReaction != ETerCombatReaction::None)
	{
		AnimInstance->Montage_SetPlayRate(ActiveReactionMontage, PlayRate);
	}
}

void UTerCombatComponent::BeginGuardReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection,
	const float IncomingPoiseDamage)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || ActiveReaction != ETerCombatReaction::None)
	{
		return;
	}

	ClearGuardReaction();
	ActiveGuardReaction = Reaction;
	GuardImpactPoiseDamage = IncomingPoiseDamage;
	if (Reaction == ETerCombatReaction::GuardHit)
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 1);
	}
	const bool bPlaying = PlayReactionAnimation(Reaction, AttackDirection);
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
	if (!bPlaying && ActiveGuardReaction == Reaction)
	{
		FinishGuardReaction();
	}
}

void UTerCombatComponent::FinishGuardReaction()
{
	const ETerCombatReaction FinishedReaction = ActiveGuardReaction;
	if (FinishedReaction == ETerCombatReaction::None)
	{
		return;
	}

	ClearGuardReaction();
	OnReactionFinished.Broadcast(FinishedReaction);
}

void UTerCombatComponent::ClearGuardReaction()
{
	if (ActiveGuardReaction == ETerCombatReaction::None)
	{
		return;
	}

	ActiveGuardReaction = ETerCombatReaction::None;
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 0);
	}
}

void UTerCombatComponent::BroadcastDefenseMessage(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const ETerDamageDefenseResult DefenseResult)
{
	if (!GetWorld() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	FTerCombatDefenseMessage Message;
	Message.Defender = GetOwner();
	Message.Attacker = EffectContext.GetEffectCauser()
		? EffectContext.GetEffectCauser()
		: EffectContext.GetOriginalInstigator();
	Message.DefenseResult = DefenseResult;
	Message.AttackDirection = CombatHitData.GetAttackDirection();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Message_Defense, Message);
}

void UTerCombatComponent::RefreshStateWindowTag(const FGameplayTag& StateTag)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem)
	{
		return;
	}

	int32 OpenWindowCount = 0;
	for (const TPair<FGuid, FGameplayTag>& Window : StateWindows)
	{
		if (Window.Value == StateTag)
		{
			++OpenWindowCount;
		}
	}
	AbilitySystem->SetLooseGameplayTagCount(StateTag, OpenWindowCount);
}

void UTerCombatComponent::ClearOwnedStateTags()
{
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 0);
	}
}
