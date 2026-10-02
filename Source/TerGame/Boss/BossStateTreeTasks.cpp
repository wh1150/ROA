#include "Boss/BossStateTreeTasks.h"

#include "Boss/BossAIController.h"
#include "Boss/BossBaseCharacter.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "AbilitySystemComponent.h"
#include "StateTreeExecutionContext.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"

EStateTreeRunStatus FBossTurnToTargetTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	Data.bRotationPolicySaved = false;
	Data.ActiveTurnMontage = nullptr;
	Data.TurnElapsed = 0.0f;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->StopMovement();
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Data.bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	Data.bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	Data.bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	Data.bRotationPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;

	// 작은 각도는 기존 회전으로 보정하고, 큰 각도는 발 돌리기 동작을 재생한다.
	Data.TurnStartYaw = Boss->GetActorRotation().Yaw;
	Data.TurnYawDelta = FMath::FindDeltaAngleDegrees(Data.TurnStartYaw,
		(Data.AIController->TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw);
	if (FMath::Abs(Data.TurnYawDelta) >= 45.0f)
	{
		const bool bTurnLeft = Data.TurnYawDelta < 0.0f;
		const bool bTurn180 = FMath::Abs(Data.TurnYawDelta) >= 135.0f;
		UAnimMontage* Montage = bTurn180
			? (bTurnLeft ? Data.AIController->Turn180LeftMontage.Get() : Data.AIController->Turn180RightMontage.Get())
			: (bTurnLeft ? Data.AIController->Turn90LeftMontage.Get() : Data.AIController->Turn90RightMontage.Get());
		if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && Montage)
		{
			Data.TurnDuration = AnimInstance->Montage_Play(Montage);
			if (Data.TurnDuration > 0.0f)
			{
				Data.ActiveTurnMontage = Montage;
			}
		}
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossTurnToTargetTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	if (Data.ActiveTurnMontage)
	{
		// 도중에 타겟이 움직여도 선택한 동작을 유지한다. 완료 후 Evaluate에서 다시 판단한다.
		Data.TurnElapsed += DeltaTime;
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = Data.TurnStartYaw + Data.TurnYawDelta * FMath::Clamp(Data.TurnElapsed / Data.TurnDuration, 0.0f, 1.0f);
		Boss->SetActorRotation(Rotation);
		UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance();
		return AnimInstance && AnimInstance->Montage_IsActive(Data.ActiveTurnMontage)
			? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
	}
	Data.AIController->TurnTowardsTarget(DeltaTime);
	// 타겟이 멀어진 경우도 판단 상태로 돌아가 접근을 다시 선택한다.
	return Data.AIController->GetDesiredAction() == EBossAction::TurnToTarget ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

void FBossTurnToTargetTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (Boss && Data.ActiveTurnMontage)
	{
		if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && AnimInstance->Montage_IsActive(Data.ActiveTurnMontage))
		{
			AnimInstance->Montage_Stop(0.15f, Data.ActiveTurnMontage);
		}
	}
	Data.ActiveTurnMontage = nullptr;
	if (Boss && Data.bRotationPolicySaved)
	{
		Boss->GetCharacterMovement()->bOrientRotationToMovement = Data.bPreviousOrientRotationToMovement;
		Boss->GetCharacterMovement()->bUseControllerDesiredRotation = Data.bPreviousUseControllerDesiredRotation;
		Boss->bUseControllerRotationYaw = Data.bPreviousUseControllerRotationYaw;
	}
	Data.bRotationPolicySaved = false;
}

EStateTreeRunStatus FBossAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AbilityHandle = FGameplayAbilitySpecHandle();
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor))
	{
		return EStateTreeRunStatus::Failed;
	}
	const EBossAction Action = Data.AIController->GetDesiredAction();
	if (Action != EBossAction::Attack && Action != EBossAction::Reposition)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->StopMovement();
	UBossPatternData* Pattern = Boss->PatternSelector->SelectPattern(Data.AIController->DistanceToTarget,
		Action == EBossAction::Reposition ? EBossPatternPurpose::Reposition : EBossPatternPurpose::Attack);
	return Boss->ActivatePattern(Pattern, Data.AbilityHandle) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FBossAttackTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Data.AbilityHandle);
	if (Spec && Spec->IsActive())
	{
		return EStateTreeRunStatus::Running;
	}
	return Boss->WasLastPatternCancelled() ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Succeeded;
}

void FBossAttackTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr)
	{
		Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Data.AbilityHandle);
	}
}
