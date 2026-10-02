#include "Boss/BossAttackAbility.h"

#include "Boss/BossBaseCharacter.h"
#include "Boss/BossAIController.h"
#include "Boss/BossGameplayTags.h"
#include "Boss/BossPatternData.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

UBossAttackAbility::UBossAttackAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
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
	if (ABossAIController* AI = Cast<ABossAIController>(Boss->GetController())) { AI->StopMovement(); }
	Movement->StopMovementImmediately();
	Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Boss.Event")), nullptr, false, false);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	EventTask->ReadyForActivation();
	ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
	if (AI && IsValid(AI->TargetActor)
		&& CanPrepareAtDistance(FVector::Dist2D(Boss->GetActorLocation(), AI->TargetActor->GetActorLocation())))
	{
		PlayPatternMontage(PreparationMontage, true);
	}
	else { StartAttackMontage(); }
}

bool UBossAttackAbility::CanPrepareAtDistance(float Distance) const
{
	return PreparationMontage && Distance <= PreparationMaxTargetDistance;
}

void UBossAttackAbility::PlayPatternMontage(UAnimMontage* Montage, bool bPreparation)
{
	bPlayingPreparation = bPreparation;
	PlayingMontage = Montage;
	AttackPhase = bPreparation ? EBossAttackPhase::Preparation : EBossAttackPhase::Windup;
	// 루트 회전은 애니메이션이 소유한다. 수동 Yaw 보정을 같은 구간에 겹치지 않는다.
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(bTrackDuringWindup && !Montage->HasRootMotion());
	}

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage);
	if (bPreparation) { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnPreparationCompleted); }
	else { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted); }
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UBossAttackAbility::StartAttackMontage()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	const FVector Offset = AI && IsValid(AI->TargetActor) ? AI->TargetActor->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
	const float Angle = Boss ? FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw) : 0.0f;
	if (!Boss || Boss->IsDead() || Boss->IsStaggered()
		|| (AI && !IsValid(AI->TargetActor))
		|| (Pattern && AI && (!Pattern->IsInExecutionRange(Offset.Size2D())
			|| (Pattern->Purpose == EBossPatternPurpose::Attack && FMath::Abs(Angle)
				> (Pattern->StartFacingTolerance >= 0.0f ? Pattern->StartFacingTolerance : AI->AttackFacingTolerance)))))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	PlayPatternMontage(AttackMontage, false);
}

void UBossAttackAbility::OnPreparationCompleted()
{
	StopPatternMovement();
	if (IsActive()) { StartAttackMontage(); }
}

void UBossAttackAbility::StartPatternMovement()
{
	StopPatternMovement();
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const float Speed = bPlayingPreparation ? PreparationMovementSpeed : MovementSpeed;
	const FVector LocalDirection = bPlayingPreparation ? PreparationMovementDirection : MovementDirection;
	// 루트 이동이 있는 클립과 수치 이동을 겹치지 않는다. 이동 방향은 구간 시작 때 확정한다.
	if (!Boss || Speed <= 0.0f || !PlayingMontage || PlayingMontage->HasRootMotion() || AttackPhase == EBossAttackPhase::Recovery) { return; }
	const FVector Direction = Boss->GetActorRotation().RotateVector(LocalDirection).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("BossPatternMovement"),
		Direction, Speed, -1.0f, false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
	MovementTask->ReadyForActivation();
}

void UBossAttackAbility::StopPatternMovement()
{
	if (MovementTask)
	{
		MovementTask->EndTask();
		MovementTask = nullptr;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

void UBossAttackAbility::OnGameplayEvent(FGameplayEventData EventData)
{
	if (EventData.EventTag == BossGameplayTags::Event_Commit || EventData.EventTag == BossGameplayTags::Event_Tracking_End
		|| EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAttackTracking(false);
		}
	}
	else if (EventData.EventTag == BossGameplayTags::Event_Tracking_Begin && AttackPhase != EBossAttackPhase::Recovery
		&& PlayingMontage && !PlayingMontage->HasRootMotion())
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { Boss->SetAttackTracking(true); }
	}
	if (EventData.EventTag == BossGameplayTags::Event_Movement_Begin) { StartPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_Movement_End) { StopPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin) { AttackPhase = EBossAttackPhase::Active; }
	if (EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		AttackPhase = EBossAttackPhase::Recovery;
		StopPatternMovement();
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
	StopPatternMovement();
	PlayingMontage = nullptr;
	AttackPhase = EBossAttackPhase::Inactive;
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
