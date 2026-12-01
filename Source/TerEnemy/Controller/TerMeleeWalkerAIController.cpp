#include "TerMeleeWalkerAIController.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Squad/MeleeSquad/TerMeleeSquadSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"

ATerMeleeWalkerAIController::ATerMeleeWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

ATerMeleeWalkerCharacter* ATerMeleeWalkerAIController::GetMeleeEnemy() const
{
	return Cast<ATerMeleeWalkerCharacter>(ControlledEnemy);
}

bool ATerMeleeWalkerAIController::StartApproach()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(Enemy) || !IsValid(TargetPlayer)) return false;

	// 공격권 확인
	UTerMeleeSquadSubsystem* SquadSubsystem = Enemy->GetMeleeSquadSubsystem();
	if (!IsValid(SquadSubsystem)) return false;
	if (!SquadSubsystem->HasAttackToken(Enemy))
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeRequested);
		return true;
	}

	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->DefaultWalkSpeed;

	EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, 150.f);
	if (Result == EPathFollowingRequestResult::Failed || !Enemy->TryCalculateAttackStartDistance(CurrentMinAttackStartDistance))
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFinished);
		return true;
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ApproachRequestID = GetCurrentMoveRequestID();
	}

	GetWorld()->GetTimerManager().SetTimer(CheckApproachDistanceTimerHandle, this, &ATerMeleeWalkerAIController::CheckApproachDistance, 0.1f, true);
	return true;
}

bool ATerMeleeWalkerAIController::StartChase()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer)) return false;

	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->DefaultWalkSpeed;

	EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, 150.f);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ChaseFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ChaseFinished);
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ChaseRequestID = GetCurrentMoveRequestID();
	}

	// Chase 중 플레이어가 너무 멀어지면 추격 취소 필요함.
	GetWorld()->GetTimerManager().SetTimer(CheckNeedChaseTimerHandle, this, &ATerMeleeWalkerAIController::CheckNeedChase, 0.1f, true);

	return true;
}

void ATerMeleeWalkerAIController::CheckApproachDistance()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer))
	{
		StopMovement();
		GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
		return;
	}

	const FVector ToPlayer = TargetPlayer->GetActorLocation() - Enemy->GetActorLocation();
	const float TargetYaw = ToPlayer.Rotation().Yaw;
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, TargetYaw));

	const float Dist = ToPlayer.Size2D();
	if (ShouldLosePlayer(Dist, Enemy->MaxChaseDistance))
	{
		ApproachRequestID = FAIRequestID::InvalidRequest;
		StopMovement();
		Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
		GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		BroadcastPlayerLost();
		return;
	}
	if (Dist <= CurrentMinAttackStartDistance)
	{
		StopMovement();
		if (YawError <= 15.f)
		{
			Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
			GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
			SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFinished);
		}
	}
}

void ATerMeleeWalkerAIController::CheckNeedChase()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer))
	{
		StopMovement();
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		return;
	}

	const float Dist = (TargetPlayer->GetActorLocation() - Enemy->GetActorLocation()).Size2D();
	const float RemainingDistance = FVector::Dist2D(Enemy->GetActorLocation(), CurrentStrafeGoal);
	const float DecisionDistance = 20.f + Enemy->StrafeWalkSpeed * 0.3f;

	// Strafe 중 목적지에 도착하기 전에 행동 선택
	if (StrafeRequestID.IsValid() && RemainingDistance <= DecisionDistance)
	{
		const float ApproachProbability = 0.25 + 0.5 * Enemy->Aggressiveness;
		StrafeRequestID = FAIRequestID::InvalidRequest;
		if (FMath::RandRange(0.0, 1.0) < ApproachProbability)
		{
			GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
			StopMovement();
			SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachRequested);
		}
		else StartStrafe();
		return;
	}

	// Strafe 중 거리가 멀어졌을 때 Chase한다. 이 함수는 Chase 중일 때도 호출되므로 Chase 중 Chase가 다시 발생하지 않아야 함.
	if (StrafeRequestID.IsValid() && Dist >= Enemy->NeedChaseDistance && !ShouldLosePlayer(Dist, Enemy->MaxChaseDistance))
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		StopMovement();
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_NeedChase);
		return;
	}
	if (ShouldLosePlayer(Dist, Enemy->MaxChaseDistance))
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		ChaseRequestID = FAIRequestID::InvalidRequest;
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		StopMovement();
		BroadcastPlayerLost();
	}
}

bool ATerMeleeWalkerAIController::StartBackStep()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->StrafeWalkSpeed;

	const FVector CurrentLocation = Enemy->GetActorLocation();
	const FVector Backward = -Enemy->GetActorForwardVector() * FMath::RandRange(200.f, 300.f);
	const FVector SideOffset = Enemy->GetActorRightVector() * FMath::FRandRange(-100.0f, 100.0f);

	const FVector TargetLocation = CurrentLocation + Backward + SideOffset;

	FAIMoveRequest MoveRequest(TargetLocation);
	MoveRequest.SetAcceptanceRadius(20.f);
	FPathFollowingRequestResult Result = MoveTo(MoveRequest);

	if (Result.Code == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_BackStepFailed);
		return false;
	}
	if (Result.Code == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_BackStepFinished);
	}
	if (Result.Code == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(false);
		BackStepRequestID = Result.MoveId;
	}

	return true;
}

bool ATerMeleeWalkerAIController::StartStrafe()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer)) return false;

	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->StrafeWalkSpeed;

	const FVector EnemyLocation = Enemy->GetActorLocation();
	const FVector PlayerLocation = TargetPlayer->GetActorLocation();
	const FVector ToEnemy = EnemyLocation - PlayerLocation;
	const FVector Direction = ToEnemy.GetSafeNormal();
	const float Distance = ToEnemy.Size2D();

	const float OrbitRadius = FMath::Clamp(Distance, 350.f, 450.f);
	float Angle = FMath::RandRange(30.f, 100.f);
	if (FMath::RandBool()) Angle *= -1;
	const FVector RotateDirection = Direction.RotateAngleAxis(Angle, FVector::UpVector);

	FVector TargetLocation = PlayerLocation + RotateDirection * OrbitRadius;
	CurrentStrafeGoal = TargetLocation;
	const EPathFollowingRequestResult::Type Result = MoveToLocation(TargetLocation, 20.f, false, true, true, true);

	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeFinished);
		return true;
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(false);
		StrafeRequestID = GetCurrentMoveRequestID();
	}

	// Strafe 중 플레이어가 너무 멀어지는 경우 체크
	GetWorld()->GetTimerManager().SetTimer(CheckNeedChaseTimerHandle, this, &ATerMeleeWalkerAIController::CheckNeedChase, 0.1f, true);
	return true;
}

bool ATerMeleeWalkerAIController::DecideAndRequestApproachOrStrafe()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer)) return false;

	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->DefaultWalkSpeed;

	ChaseRequestID = FAIRequestID::InvalidRequest;
	StopMovement();

	const float ApproachProbability = 0.25 + 0.5 * Enemy->Aggressiveness;
	if (FMath::RandRange(0.0, 1.0) < ApproachProbability)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachRequested);
	}
	else
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeRequested);
	}

	return true;
}

EPathFollowingRequestResult::Type ATerMeleeWalkerAIController::StartChargeMovement(float AcceptanceRadius)
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	if (!IsValid(TargetPlayer)) return EPathFollowingRequestResult::Failed;

	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;

	const EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, AcceptanceRadius);
	ChargeRequestID = Result == EPathFollowingRequestResult::RequestSuccessful ? GetCurrentMoveRequestID() : FAIRequestID::InvalidRequest;
	return Result;
}

void ATerMeleeWalkerAIController::StopChargeMovement()
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	ChargeRequestID = FAIRequestID::InvalidRequest;
	StopMovement();

	// 폰 Destroy 시 UnPossess가 ASC 정리(돌진 GA 종료)보다 먼저 와서 null일 수 있다.
	if (IsValid(Enemy))
	{
		Enemy->GetCharacterMovement()->StopMovementImmediately();
	}
}

void ATerMeleeWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	ATerMeleeWalkerCharacter* Enemy = GetMeleeEnemy();
	// Charge 이동 종료 시 Delegate 활성
	if (ChargeRequestID.IsValid() && RequestID == ChargeRequestID)
	{
		ChargeRequestID = FAIRequestID::InvalidRequest;
		OnChargeMoveFinished.ExecuteIfBound(Result);
		return;
	}

	if (!IsValid(TargetPlayer)) return;

	const bool bApproachCompleted = ApproachRequestID.IsValid() && RequestID == ApproachRequestID;
	const bool bBackStepCompleted = BackStepRequestID.IsValid() && RequestID == BackStepRequestID;
	const bool bStrafeCompleted = StrafeRequestID.IsValid() && RequestID == StrafeRequestID;
	const bool bChaseCompleted = ChaseRequestID.IsValid() && RequestID == ChaseRequestID;
	if (!bApproachCompleted && !bBackStepCompleted && !bStrafeCompleted
		&& !bChaseCompleted) return;

	GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);

	const float Distance = (Enemy->GetActorLocation() - TargetPlayer->GetActorLocation()).Size2D();
	if (ShouldLosePlayer(Distance, Enemy->MaxChaseDistance))
	{
		BroadcastPlayerLost();
		return;
	}

	if (bApproachCompleted)
	{
		ApproachRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ApproachFinished : TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
	}
	else if (bBackStepCompleted)
	{
		BackStepRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_BackStepFinished : TerEnemyNativeGameplayTags::Enemy_BackStepFailed);
	}
	else if (bStrafeCompleted)
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_StrafeFinished : TerEnemyNativeGameplayTags::Enemy_StrafeFailed);
	}
	else if (bChaseCompleted)
	{
		ChaseRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ChaseFinished : TerEnemyNativeGameplayTags::Enemy_ChaseFailed);
	}
}

void ATerMeleeWalkerAIController::CancelCombatMovement()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		World->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
	}

	ApproachRequestID = FAIRequestID::InvalidRequest;
	BackStepRequestID = FAIRequestID::InvalidRequest;
	StrafeRequestID = FAIRequestID::InvalidRequest;
	ChaseRequestID = FAIRequestID::InvalidRequest;
	ChargeRequestID = FAIRequestID::InvalidRequest;

	Super::CancelCombatMovement();
}

void ATerMeleeWalkerAIController::ClearCombatDelegates()
{
	OnChargeMoveFinished.Unbind();
}
