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
#include "NiagaraFunctionLibrary.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "TimerManager.h"

void UTerChargeComboComponent::OpenTransition()
{
	if (IsAttacking() && !bCurrentAttackCharged &&
		!GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_Transition))
	{
		CachedAttackInputs.Add(CurrentAttackInput);
		if (CachedAttackInputs.Num() > 2)
		{
			CachedAttackInputs.RemoveAt(0);
		}
		const APawn* Pawn = Cast<APawn>(GetOwner());
		if (Pawn && Pawn->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
		{
			FTerPlayerUIAttackStackMessage Message;
			Message.Inputs = CachedAttackInputs;
			UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Message);
		}
	}
	if (IsAttacking() && CachedAttackInputs.Num() == 2 && !bCurrentAttackCharged &&
		!GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_Transition))
	{
		bChargeAvailable = true;
		if (UWorld* World = GetWorld())
		{
			const float Window = FMath::Max(0.01f, ChargeInputWindow);
			ChargeWindowEnd = World->GetTimeSeconds() + Window;
			World->GetTimerManager().SetTimer(ChargeWindowTimer, this,
				&ThisClass::OnChargeWindowExpired, Window, false);
		}
		if (!GetPendingAbility().IsValid())
		{
			UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
			const FGameplayTag InputTag = CurrentAttackInput == ETerAttackInput::Weak
				? TerPlayerTags::Input_Katana : TerPlayerTags::Input_GreatSword;
			if (AbilitySystem)
			{
				for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
				{
					if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
					{
						if (Spec.IsActive() && Spec.InputPressed)
						{
							bChargeFromHeldAttack = true;
							OpenInputBuffer();
							QueueAttack(Spec.Handle);
						}
						break;
					}
				}
			}
		}
	}
	Super::OpenTransition();
}

void UTerChargeComboComponent::EnterCanMove()
{
	if (IsAttacking() && !GetPendingAbility().IsValid())
	{
		ClearChargeOpportunity();
		ResetCachedAttackInputs();
	}
	Super::EnterCanMove();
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
	if (!IsChargeAvailable() || CachedAttackInputs.Num() != 2)
	{
		return false;
	}
	ChargeAttackHistory = CachedAttackInputs;
	bChargeFromHeldAttack = false;
	bChargeComplete = false;
	bCurrentAttackCharged = false;
	SetActionState(TerPlayerTags::State_Action_ChargeInput, FGameplayTagContainer());
	return true;
}

bool UTerChargeComboComponent::BeginCharge()
{
	if (GetActionState() != TerPlayerTags::State_Action_ChargeInput || !IsChargeAvailable())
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
		if (ChargeCompleteEffect && GetOwner() && GetWorld())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ChargeCompleteEffect,
				GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation());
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

void UTerChargeComboComponent::PlayChargeMotion(UGameplayAbility* Ability)
{
	ChargeAbility = Ability;
	PlayChargeMontage(ChargeStartMontage, false);
}

void UTerChargeComboComponent::StopChargeMotion()
{
	StopChargeMontage();
	ChargeAbility.Reset();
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
		Ability, NAME_None, Montage, 1.0f, NAME_None, true, 0.0f, 0.0f, true);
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
		PlayChargeMontage(ChargeLoopMontage, true);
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
