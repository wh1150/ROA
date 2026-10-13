#include "Combat/Component/TerCombatComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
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

UAnimMontage* FTerCombatReactionMontages::Resolve(
	const AActor* Target,
	const FVector& AttackDirection) const
{
	if (!Target)
	{
		return Fallback;
	}

	const FVector DirectionToAttacker = -AttackDirection.GetSafeNormal2D();
	if (DirectionToAttacker.IsNearlyZero())
	{
		return Fallback;
	}

	const float ForwardDot = FVector::DotProduct(Target->GetActorForwardVector(), DirectionToAttacker);
	const float RightDot = FVector::DotProduct(Target->GetActorRightVector(), DirectionToAttacker);
	UAnimMontage* DirectionalMontage = nullptr;
	if (FMath::Abs(ForwardDot) >= FMath::Abs(RightDot))
	{
		DirectionalMontage = ForwardDot >= 0.0f ? Front.Get() : Back.Get();
	}
	else
	{
		DirectionalMontage = RightDot >= 0.0f ? Right.Get() : Left.Get();
	}
	return DirectionalMontage ? DirectionalMontage : Fallback.Get();
}

UTerCombatComponent::UTerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	FRichCurve* SlowMotionCurve = PerfectGuardSlowMotionCurve.GetRichCurve();
	SlowMotionCurve->AddKey(0.0f, 0.2f);
	SlowMotionCurve->AddKey(0.4f, 0.2f);
	SlowMotionCurve->AddKey(1.0f, 1.0f);
	FRichCurve* DodgeCurve = DodgeSlowMotionCurve.GetRichCurve();
	DodgeCurve->AddKey(0.0f, 0.2f);
	DodgeCurve->AddKey(0.4f, 0.2f);
	DodgeCurve->AddKey(1.0f, 1.0f);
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
	bRegenerativeArmorBroken = false;
}

void UTerCombatComponent::UninitializeFromAbilitySystem()
{
	if (UWorld* World = GetWorld())
	{
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->CancelHitStop(GetOwner());
		}
	}
	EndDodgeInvulnerability();
	StopReactionAnimation();
	ClearArmorRecoveryTimers();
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
	bRegenerativeArmorBroken = false;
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

	if (Resolution.DefenseResult == ETerDamageDefenseResult::Dodged)
	{
		if (!bDodgeSucceeded)
		{
			bDodgeSucceeded = true;
			BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
			if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
			{
				TimeControl->RequestSlowMotion(*DodgeSlowMotionCurve.GetRichCurveConst(), DodgeSlowMotionDuration);
			}
		}
		return;
	}

	if (Resolution.RegenerativeArmorDamage > 0.0f)
	{
		const float Armor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		if (Armor <= 0.0f)
		{
			if (!bRegenerativeArmorBroken)
			{
				bRegenerativeArmorBroken = true;
				ClearArmorRecoveryTimers();
				if (BrokenArmorRecoveryDelay <= 0.0f)
				{
					RecoverBrokenArmor();
				}
				else if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().SetTimer(
						BrokenArmorRecoveryTimerHandle,
						this,
						&ThisClass::RecoverBrokenArmor,
						BrokenArmorRecoveryDelay,
						false);
				}
			}
		}
		else if (!bRegenerativeArmorBroken)
		{
			ScheduleArmorRecovery();
		}
	}

	if (Resolution.DefenseResult != ETerDamageDefenseResult::None)
	{
		BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
	}

	if (Resolution.bKilled)
	{
		EnterDeath(CombatHitData.GetAttackDirection());
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken)
	{
		BeginReaction(ETerCombatReaction::GuardBroken, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bArmorDepleted)
	{
		BeginReaction(ETerCombatReaction::ArmorDepleted, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bPoiseBroken)
	{
		BeginReaction(ResolvePoiseBreakReaction(Resolution.PoiseBreakOverflow), CombatHitData.GetAttackDirection());
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
	{
		BeginGuardReaction(ETerCombatReaction::PerfectGuard, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage);
		if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->RequestSlowMotion(*PerfectGuardSlowMotionCurve.GetRichCurveConst(), PerfectGuardSlowMotionDuration);
		}
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded)
	{
		BeginGuardReaction(ETerCombatReaction::GuardHit, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage);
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
			TimeControl->RequestHitStop(Attacker, GetOwner(), HitStopDuration);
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

void UTerCombatComponent::BeginDodgeInvulnerability(const float DashDuration, const float StartRatio, const float EndRatio)
{
	EndDodgeInvulnerability();
	bDodgeSucceeded = false;
	UWorld* World = GetWorld();
	if (!World || !FMath::IsFinite(DashDuration) || DashDuration <= 0.0f
		|| !FMath::IsFinite(StartRatio) || !FMath::IsFinite(EndRatio))
	{
		return;
	}

	const float Start = FMath::Clamp(StartRatio, 0.0f, 1.0f);
	const float End = FMath::Clamp(EndRatio, 0.0f, 1.0f);
	if (End <= Start)
	{
		return;
	}

	DodgeInvulnerabilityEndTime = World->GetTimeSeconds() + DashDuration * End;
	const float StartDelay = DashDuration * Start;
	if (StartDelay > 0.0f)
	{
		World->GetTimerManager().SetTimer(DodgeInvulnerabilityTimerHandle, this,
			&ThisClass::OpenDodgeInvulnerabilityWindow, StartDelay, false);
	}
	else
	{
		OpenDodgeInvulnerabilityWindow();
	}
}

void UTerCombatComponent::OpenDodgeInvulnerabilityWindow()
{
	UWorld* World = GetWorld();
	const float RemainingTime = World ? static_cast<float>(DodgeInvulnerabilityEndTime - World->GetTimeSeconds()) : 0.0f;
	if (RemainingTime <= 0.0f)
	{
		EndDodgeInvulnerability();
		return;
	}

	DodgeInvulnerabilityHandle = AddStateWindow(TerCombatGameplayTags::State_DodgeInvulnerable);
	if (DodgeInvulnerabilityHandle.IsValid())
	{
		World->GetTimerManager().SetTimer(DodgeInvulnerabilityTimerHandle, this,
			&ThisClass::EndDodgeInvulnerability, RemainingTime, false);
	}
}

void UTerCombatComponent::EndDodgeInvulnerability()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeInvulnerabilityTimerHandle);
	}
	RemoveStateWindow(DodgeInvulnerabilityHandle);
	DodgeInvulnerabilityHandle.Invalidate();
	DodgeInvulnerabilityEndTime = 0.0;
}

bool UTerCombatComponent::IsDodgeInvulnerable() const
{
	return !bDead && StateWindows.Contains(DodgeInvulnerabilityHandle)
		&& GetWorld() && GetWorld()->GetTimeSeconds() < DodgeInvulnerabilityEndTime;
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

bool UTerCombatComponent::CanEnterGuard() const
{
	return !bDead && (ActiveReaction == ETerCombatReaction::None
		|| ActiveReaction == ETerCombatReaction::PoiseBrokenSmall
		|| ActiveReaction == ETerCombatReaction::PoiseBrokenMiddle);
}

bool UTerCombatComponent::TryInterruptReactionForGuard()
{
	if (!CanEnterGuard())
	{
		return false;
	}
	if (IsReacting())
	{
		FinishReaction();
	}
	return !bDead && !IsReacting();
}

void UTerCombatComponent::FinishReaction()
{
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

void UTerCombatComponent::BeginReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || Reaction == ETerCombatReaction::None || Reaction == ETerCombatReaction::Death)
	{
		return;
	}

	const bool bRepeatGuardBreak = Reaction == ETerCombatReaction::GuardBroken
		&& ActiveReaction == ETerCombatReaction::GuardBroken;
	if (ActiveReaction != ETerCombatReaction::None && !bRepeatGuardBreak)
	{
		return;
	}

	ClearGuardReaction();
	ClearStateWindows();
	ActiveReaction = Reaction;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 1);
	if (IsStaggered())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 1);
	}
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	const bool bPlaying = PlayReactionAnimation(Reaction, AttackDirection);
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
	// Without a montage nothing ends the reaction, which would leave State_Reacting on the owner.
	if (!bPlaying && bFinishReactionWithoutMontage && ActiveReaction == Reaction)
	{
		UE_LOG(LogTer, Warning, TEXT("'%s' has no playable montage for reaction %s; finishing it immediately."),
			*GetNameSafe(GetOwner()), *UEnum::GetValueAsString(Reaction));
		FinishReaction();
	}
}

void UTerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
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
	ClearArmorRecoveryTimers();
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

bool UTerCombatComponent::PlayReactionAnimation(
	const ETerCombatReaction Reaction,
	const FVector& AttackDirection)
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
	UAnimInstance* AnimInstance = Character && Character->GetMesh()
		? Character->GetMesh()->GetAnimInstance()
		: nullptr;
	UAnimMontage* Montage = OverrideMontage ? OverrideMontage->Get()
		: Montages ? Montages->Resolve(Character, AttackDirection) : nullptr;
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
	EndDelegate.BindUObject(this, &ThisClass::HandleReactionMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
	return true;
}

void UTerCombatComponent::StopReactionAnimation()
{
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	UAnimMontage* Montage = ActiveReactionMontage;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(0.1f, Montage);
	}
}

void UTerCombatComponent::HandleReactionMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	if (Montage != ActiveReactionMontage)
	{
		return;
	}
	// Replaying the same montage interrupts its previous instance; keep tracking the new one.
	if (bInterrupted && ReactionAnimInstance.IsValid() && ReactionAnimInstance->Montage_IsActive(Montage))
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

void UTerCombatComponent::ScheduleArmorRecovery()
{
	if (ArmorRecoveryDelay <= 0.0f)
	{
		BeginArmorRecovery();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryDelayTimerHandle,
			this,
			&ThisClass::BeginArmorRecovery,
			ArmorRecoveryDelay,
			false);
	}
}

void UTerCombatComponent::BeginArmorRecovery()
{
	if (bDead || bRegenerativeArmorBroken)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		const float Interval = FMath::Max(0.01f, ArmorRecoveryTickInterval);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryTickTimerHandle,
			this,
			&ThisClass::RecoverArmorTick,
			Interval,
			true);
	}
}

void UTerCombatComponent::RecoverArmorTick()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || bRegenerativeArmorBroken)
	{
		ClearArmorRecoveryTimers();
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float RecoveredArmor = FMath::Min(
		MaxArmor,
		CurrentArmor + MaxArmor * FMath::Max(0.0f, ArmorRecoveryRatePerSecond) * FMath::Max(0.01f, ArmorRecoveryTickInterval));
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), RecoveredArmor);
	if (RecoveredArmor >= MaxArmor)
	{
		ClearArmorRecoveryTimers();
	}
}

void UTerCombatComponent::RecoverBrokenArmor()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	AbilitySystem->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
		FMath::Max(CurrentArmor, MaxArmor * FMath::Clamp(BrokenArmorRecoveryRatio, 0.0f, 1.0f)));
	bRegenerativeArmorBroken = false;
	BeginArmorRecovery();
}

void UTerCombatComponent::ClearArmorRecoveryTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().ClearTimer(BrokenArmorRecoveryTimerHandle);
	}
}

void UTerCombatComponent::ClearOwnedStateTags()
{
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_DodgeInvulnerable, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardRecovery, 0);
	}
}
