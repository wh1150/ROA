#include "TerGameplayAbility_Dash.h"

#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

UTerGameplayAbility_Dash::UTerGameplayAbility_Dash()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
}

bool UTerGameplayAbility_Dash::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	const UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	const UTerCharacterMovementProfile* Data = Movement ? Movement->GetLocomotionData() : nullptr;
	return Movement && Movement->IsMovingOnGround() && !Movement->IsDashing() &&
		Data && Data->DashSpeed > 0.0f && Data->DashDuration > 0.0f && Combo &&
		Combo->CanDash();
}

void UTerGameplayAbility_Dash::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo->AvatarActor.Get());
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	const UTerCharacterMovementProfile* Data = Movement ? Movement->GetLocomotionData() : nullptr;
	if (!Movement || !Combo || !Data || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive())
	{
		return;
	}
	FVector Direction = Movement->GetWorldMovementInput();
	if (Direction.IsNearlyZero())
	{
		Direction = Character->GetActorForwardVector();
	}
	if (!Combo->RequestDash())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive())
	{
		return;
	}
	const float DashDuration = Data->DashDuration;
	if (!Movement->StartDash(Direction, Data->DashSpeed, DashDuration, Data->DashSpeedCurve))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMovement = Movement;
	if (UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance())
	{
		DashAnimInstance = AnimInstance;
		PreviousRootMotionMode = AnimInstance->RootMotionMode;
		// Dash displacement comes from CharacterMovement, including during the attack blend-out.
		AnimInstance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
	BroadcastDashState(true);
	if (!IsActive() || ActiveMovement.Get() != Movement)
	{
		return;
	}
	UAbilityTask_WaitDelay* Task = UAbilityTask_WaitDelay::WaitDelay(this, DashDuration);
	Task->OnFinish.AddDynamic(this, &ThisClass::OnDashFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Dash::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	const bool bStarted = ActiveMovement.IsValid();
	if (UTerCharacterMovementComponent* Movement = ActiveMovement.Get())
	{
		Movement->EndDash(!bWasCancelled);
	}
	ActiveMovement.Reset();
	if (UAnimInstance* AnimInstance = DashAnimInstance.Get())
	{
		AnimInstance->SetRootMotionMode(PreviousRootMotionMode);
	}
	DashAnimInstance.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (bStarted)
	{
		BroadcastDashState(false);
	}
}

void UTerGameplayAbility_Dash::OnDashFinished()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Dash::BroadcastDashState(bool bStarted)
{
	if (!GetWorld() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerPlayerActionStateMessage Message;
	Message.Character = GetAvatarActorFromActorInfo();
	Message.PreviousState = bStarted ? FGameplayTag() : TerPlayerTags::State_Action_Dash;
	Message.State = bStarted ? TerPlayerTags::State_Action_Dash : FGameplayTag();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Player_ActionStateChanged, Message);
}
