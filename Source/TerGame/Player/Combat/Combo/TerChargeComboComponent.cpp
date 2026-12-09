#include "TerChargeComboComponent.h"

#include "Abilities/GameplayAbility.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Player/TerPlayerTags.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "Player/TerPlayerUIMessages.h"
#include "TimerManager.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

void UTerChargeComboComponent::OpenTransition()
{
	if (IsAttacking() && !bCurrentAttackAirborne && !GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_Transition))
	{
		if (CurrentAttackInput == ETerAttackInput::Strong)
		{
			ResetCachedAttackInputs();
		}
		else
		{
			if (CachedAttackInputs.Num() == 4)
			{
				CachedAttackInputs.Reset();
			}
			CachedAttackInputs.Add(CurrentAttackInput);
			const APawn* Pawn = Cast<APawn>(GetOwner());
			if (Pawn && Pawn->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
			{
				FTerPlayerUIAttackStackMessage Message;
				Message.Inputs = CachedAttackInputs;
				UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Message);
			}
		}
	}
	Super::OpenTransition();
}

void UTerChargeComboComponent::EnterCanMove()
{
	if (IsAttacking() && !GetPendingAbility().IsValid() &&
		(CurrentAttackInput == ETerAttackInput::Strong || ComboGraceTime <= 0.0f || !GetWorld()))
	{
		ClearChargeOpportunity();
		ResetCachedAttackInputs();
	}
	Super::EnterCanMove();
}

void UTerChargeComboComponent::OnBurstGraceExpired()
{
	ClearChargeOpportunity();
	ResetCachedAttackInputs();
	Super::OnBurstGraceExpired();
}

void UTerChargeComboComponent::RestartWeakCombo()
{
	ResetCachedAttackInputs();
	Super::RestartWeakCombo();
}

FGameplayAbilitySpecHandle UTerChargeComboComponent::FinishAttack(bool bWasCancelled)
{
	if (IsChargeActive())
	{
		ResetCombo();
		return FGameplayAbilitySpecHandle();
	}
	return Super::FinishAttack(bWasCancelled);
}

void UTerChargeComboComponent::ResetCombo()
{
	StopChargeMotion();
	ClearChargeOpportunity();
	bChargeFromHeldAttack = false;
	ChargeAttackHistory.Reset();
	ResetCachedAttackInputs();
	bChargeComplete = false;
	bCurrentAttackCharged = false;
	Super::ResetCombo();
}

bool UTerChargeComboComponent::CanDash() const
{
	return IsChargeActive() || Super::CanDash();
}

bool UTerChargeComboComponent::RequestDash()
{
	if (IsChargeActive())
	{
		OnMovementRequested.Broadcast();
		return !IsChargeActive();
	}
	return Super::RequestDash();
}

bool UTerChargeComboComponent::RequestGuard()
{
	if (IsChargeActive())
	{
		OnMovementRequested.Broadcast();
		return !IsChargeActive() && !IsAttacking();
	}
	return Super::RequestGuard();
}

bool UTerChargeComboComponent::RequestMovement()
{
	return !IsChargeActive() && Super::RequestMovement();
}

ETerComboState UTerChargeComboComponent::GetComboState() const
{
	if (GetActionState() == TerPlayerTags::State_Action_ChargeInput)
	{
		return ETerComboState::ChargeInput;
	}
	if (GetActionState() == TerPlayerTags::State_Action_Charge)
	{
		return bChargeComplete ? ETerComboState::Charged : ETerComboState::Charging;
	}
	return Super::GetComboState();
}

void UTerChargeComboComponent::GetActionDetailTags(FGameplayTagContainer& OutTags) const
{
	Super::GetActionDetailTags(OutTags);
	if (bChargeComplete && GetActionState() == TerPlayerTags::State_Action_Charge)
	{
		OutTags.AddTag(TerPlayerTags::State_Action_Charge_Complete);
	}
}

bool UTerChargeComboComponent::IsChargeAvailable() const
{
	return bChargeAvailable && (!GetWorld() || GetWorld()->GetTimeSeconds() < ChargeWindowEnd);
}

bool UTerChargeComboComponent::IsChargeActive() const
{
	return GetActionState() == TerPlayerTags::State_Action_ChargeInput ||
		GetActionState() == TerPlayerTags::State_Action_Charge;
}

void UTerChargeComboComponent::PrepareAttack(bool bChargeRequested)
{
	if (bChargeRequested)
	{
		AttackHistory = CachedAttackInputs;
	}
	else
	{
		ClearChargeOpportunity();
		bChargeFromHeldAttack = false;
		if (AttackHistory.Num() == 2)
		{
			AttackHistory.Reset();
		}
	}
}

bool UTerChargeComboComponent::BeginChargeInput()
{
	if (IsAttacking() || IsChargeActive() || !AttackHistory.IsEmpty())
	{
		return false;
	}
	ChargeAttackHistory.Reset();
	bChargeFromHeldAttack = false;
	bChargeComplete = false;
	bCurrentAttackCharged = false;
	SetActionState(TerPlayerTags::State_Action_ChargeInput, FGameplayTagContainer());
	return true;
}

bool UTerChargeComboComponent::BeginCharge()
{
	if (GetActionState() != TerPlayerTags::State_Action_ChargeInput)
	{
		return false;
	}
	ClearChargeOpportunity();
	AttackHistory.Reset();
	ResetCachedAttackInputs();
	SetActionState(TerPlayerTags::State_Action_Charge, FGameplayTagContainer());
	return true;
}

void UTerChargeComboComponent::CompleteCharge()
{
	if (GetActionState() == TerPlayerTags::State_Action_Charge && !bChargeComplete)
	{
		bChargeComplete = true;
		RefreshActionDetailTags();
		if (ChargeCompleteEffect && GetOwner() && GetWorld())
		{
			UTerBulletTimeNiagaraComponent::Spawn(ChargeCompleteEffect, GetOwner(),
				FTransform(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation()));
		}
	}
}

void UTerChargeComboComponent::BeginReleasedAttack(ETerAttackInput Input, bool bCharged)
{
	TArray<ETerAttackInput> ReleasedHistory = MoveTemp(ChargeAttackHistory);
	ResetCombo();
	if (bCharged)
	{
		AttackHistory = MoveTemp(ReleasedHistory);
	}
	BeginAttack(Input);
	bCurrentAttackCharged = bCharged;
}

void UTerChargeComboComponent::ResetCachedAttackInputs()
{
	if (CachedAttackInputs.IsEmpty())
	{
		return;
	}
	CachedAttackInputs.Reset();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn && Pawn->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(
			TerPlayerTags::UI_AttackStack_Reset, FTerPlayerUIEmptyMessage());
	}
}

void UTerChargeComboComponent::ClearChargeOpportunity()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChargeWindowTimer);
	}
	bChargeAvailable = false;
	ChargeWindowEnd = 0.0;
}

void UTerChargeComboComponent::OnChargeWindowExpired()
{
	ClearChargeOpportunity();
	OnMovementRequested.Broadcast();
	ResetCombo();
}

void UTerChargeComboComponent::PlayChargeMotion(UGameplayAbility* Ability, const UTerChargeMotionData* MotionData)
{
	ChargeAbility = Ability;
	ChargeMotionData = MotionData;
	PlayChargeMontage(MotionData ? MotionData->StartMotion.Get() : nullptr, false);
}

void UTerChargeComboComponent::StopChargeMotion()
{
	StopChargeMontage();
	ChargeAbility.Reset();
	ChargeMotionData.Reset();
}

void UTerChargeComboComponent::OnChargeMotionCancelled()
{
	OnMovementRequested.Broadcast();
}

void UTerChargeComboComponent::PlayChargeMontage(UAnimMontage* Montage, bool bLoop)
{
	StopChargeMontage();
	UGameplayAbility* Ability = ChargeAbility.Get();
	if (!Ability || !Ability->IsActive() || !Montage)
	{
		OnChargeMotionCancelled();
		return;
	}
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		Ability, NAME_None, Montage, 1.0f, NAME_None, true, 1.0f, 0.0f, true);
	ChargeMontageTask = Task;
	if (bLoop)
	{
		Task->OnCompleted.AddDynamic(this, &ThisClass::OnChargeMotionCancelled);
	}
	else
	{
		Task->OnBlendOut.AddDynamic(this, &ThisClass::OnChargeStartCompleted);
	}
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnChargeMotionCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnChargeMotionCancelled);
	Task->ReadyForActivation();
	if (!Ability->IsActive() || ChargeMontageTask != Task)
	{
		return;
	}
	UAnimInstance* AnimInstance = Ability->GetCurrentActorInfo()->GetAnimInstance();
	FAnimMontageInstance* MontageInstance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!MontageInstance)
	{
		OnChargeMotionCancelled();
		return;
	}
	MontageInstance->bEnableAutoBlendOut = true;
	if (bLoop && Montage->GetNumSections() > 0)
	{
		for (int32 SectionIndex = 0; SectionIndex < Montage->GetNumSections(); ++SectionIndex)
		{
			const int32 NextSectionIndex = (SectionIndex + 1) % Montage->GetNumSections();
			AnimInstance->Montage_SetNextSection(Montage->GetSectionName(SectionIndex),
				Montage->GetSectionName(NextSectionIndex), Montage);
		}
	}
}

void UTerChargeComboComponent::OnChargeStartCompleted()
{
	const UGameplayAbility* Ability = ChargeAbility.Get();
	if (Ability && Ability->IsActive() && GetActionState() == TerPlayerTags::State_Action_Charge)
	{
		const UTerChargeMotionData* MotionData = ChargeMotionData.Get();
		PlayChargeMontage(MotionData ? MotionData->LoopMotion.Get() : nullptr, true);
	}
}

void UTerChargeComboComponent::StopChargeMontage()
{
	if (!ChargeMontageTask)
	{
		return;
	}
	ChargeMontageTask->OnCompleted.Clear();
	ChargeMontageTask->OnBlendOut.Clear();
	ChargeMontageTask->OnInterrupted.Clear();
	ChargeMontageTask->OnCancelled.Clear();
	ChargeMontageTask->EndTask();
	ChargeMontageTask = nullptr;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (AbilitySystem && AbilitySystem->GetAnimatingAbility() == ChargeAbility.Get())
	{
		AbilitySystem->CurrentMontageStop();
	}
}
