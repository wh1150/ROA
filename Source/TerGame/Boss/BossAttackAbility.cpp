#include "Boss/BossAttackAbility.h"

#include "Boss/BossBaseCharacter.h"
#include "Boss/BossGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "GameFramework/CharacterMovementComponent.h"

UBossAttackAbility::UBossAttackAbility()
{
	ActivationOwnedTags.AddTag(BossGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Staggered);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Dead);
}

void UBossAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(ActorInfo->AvatarActor.Get());
	if (!Boss || !AttackMontage)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	// GAS의 Commit은 비용/쿨다운 확정이다. 애니메이션 방향 확정 Notify와 별개다.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	bMovementPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	Boss->SetAttackTracking(bTrackDuringWindup);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Boss.Event")), nullptr, false, false);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	EventTask->ReadyForActivation();

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, AttackMontage);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UBossAttackAbility::OnGameplayEvent(FGameplayEventData EventData)
{
	if (EventData.EventTag == BossGameplayTags::Event_Commit)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAttackTracking(false);
		}
	}
	HandleBossEvent(EventData);
	OnAttackEvent(EventData);
}

void UBossAttackAbility::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UBossAttackAbility::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UBossAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(false);
		if (bMovementPolicySaved)
		{
			Boss->GetCharacterMovement()->bOrientRotationToMovement = bPreviousOrientRotationToMovement;
			Boss->GetCharacterMovement()->bUseControllerDesiredRotation = bPreviousUseControllerDesiredRotation;
			Boss->bUseControllerRotationYaw = bPreviousUseControllerRotationYaw;
		}
	}
	bMovementPolicySaved = false;
	OnAttackFinished(bWasCancelled);
	// Super가 Ability Task와 Montage를 정리하고 ActivationOwnedTags를 해제한다.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bEndingAttack = false;
}
