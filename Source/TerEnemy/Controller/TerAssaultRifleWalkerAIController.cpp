#include "TerAssaultRifleWalkerAIController.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Physics/TerPhysics.h"
#include "TimerManager.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"

ATerAssaultRifleWalkerAIController::ATerAssaultRifleWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void ATerAssaultRifleWalkerAIController::CancelCombatMovement()
{
	if (IsMovingToAttackPosition())
	{
		GetAssaultRifleWalkerCharacter()->GetCharacterMovement()->bOrientRotationToMovement = false;
	}
	MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
	AttackStrafeRequestID = FAIRequestID::InvalidRequest;
	bAttackStrafing = false;
	
	FTimerManager& Manager = GetWorld()->GetTimerManager();
	Manager.ClearTimer(AttackPositionSightTimerHandle);
	Manager.ClearTimer(AttackStrafeSightTimerHandle);
	if (ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter())
	{
		Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
		Enemy->bEaseAimOnStrafeEntry = false;
	}
	Super::CancelCombatMovement();
}

bool ATerAssaultRifleWalkerAIController::CanStartCombatMovement() const
{
	const ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	return IsValid(Enemy) && IsValid(TargetPlayer) && !Enemy->bPlayerDead
		&& !Enemy->CombatComponent->IsReacting() && !Enemy->CombatComponent->IsDead();
}

void ATerAssaultRifleWalkerAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	const bool bCanRotateBody = bUpdatePawn && (!IsValid(Enemy) || Enemy->bStanding);
	Super::UpdateControlRotation(DeltaTime, bCanRotateBody && !bAttackStrafing && !IsMovingToAttackPosition());
	if (!IsValid(Enemy) || IsMovingToAttackPosition()) return;

	if (bCanRotateBody && Enemy->bAimOffsetEnabled && CanStartCombatMovement())
	{
		// 이동 방향과 무관하게 하체는 현재 방향에서 최단 경로로 플레이어를 바라본다. 상체의 월드 조준은 유지하고,
		// 하체와의 비틀림은 MaxAimTwist로 제한해 플레이어가 조준 뒤로 돌아가도 AO가 뒤쪽 경계를 넘어 뒤집히지 않게 한다.
		const float ActorYaw = Enemy->GetActorRotation().Yaw;
		const float AimYaw = Enemy->AimWorldRotation.Yaw;
		const float TargetYaw = bAttackStrafing ? (TargetPlayer->GetActorLocation() - Enemy->GetActorLocation()).Rotation().Yaw : ActorYaw;
		const float Twist = FMath::FindDeltaAngleDegrees(AimYaw, TargetYaw);
		const float NewYaw = AimYaw + FMath::Clamp(Twist, -Enemy->MaxAimTwist, Enemy->MaxAimTwist);
		float BodyTurnRate = Enemy->DefaultTurnRate;
		if (bAttackStrafing && Enemy->bEaseAimOnStrafeEntry)
		{
			constexpr float MaxStrafeEntryTurnRate = 270.f;
			const float RemainingYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(ActorYaw, NewYaw));
			BodyTurnRate = FMath::Clamp(RemainingYaw * 5.f, BodyTurnRate, FMath::Max(BodyTurnRate, MaxStrafeEntryTurnRate));
		}
		const float NextYaw = FMath::FixedTurn(ActorYaw, NewYaw, BodyTurnRate * DeltaTime);
		Enemy->SetActorRotation(FRotator(0.f, FRotator::NormalizeAxis(NextYaw), 0.f));
		if (bAttackStrafing)
		{
			// Preserve the world aim before interpolating the offset in the new body frame.
			Enemy->ContinuousAimYaw -= FMath::FindDeltaAngleDegrees(ActorYaw, NextYaw);
		}
	}
	if (Enemy->bAimOffsetEnabled) Enemy->UpdateAimOffset(DeltaTime);
}

ATerAssaultRifleWalkerCharacter* ATerAssaultRifleWalkerAIController::GetAssaultRifleWalkerCharacter() const
{
	return Cast<ATerAssaultRifleWalkerCharacter>(ControlledEnemy);
}

bool ATerAssaultRifleWalkerAIController::IsAimBlockedByWorld(const FVector& Start, const FVector& End, const ATerAssaultRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const
{
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(TerObjectType::Obstacle);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleAimObstacle), false, &Enemy);
	QueryParams.AddIgnoredActor(&Player);

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Start, End, ObjectParams, QueryParams);
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor()->IsA<ATerWalkerCharacter>()) continue;
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (IsValid(Component) && Component->GetCollisionResponseToChannel(TerTraceChannel::Combat) == ECR_Block)
		{
			return true;
		}
	}
	return false;
}

bool ATerAssaultRifleWalkerAIController::StartMoveToAttackPosition()
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	if (!CanStartCombatMovement() || Enemy->IsAttackActive()) return false;
	CancelCombatMovement();

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->MaxWalkSpeed = Enemy->DefaultWalkSpeed;

	FVector MuzzleLocation;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!Enemy->GetMuzzleRay(MuzzleLocation, MuzzleDirection) || !Enemy->GetPlayerAimLocation(AimLocation))
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
		return false;
	}
	
	if (IsAimBlockedByWorld(MuzzleLocation, AimLocation, *Enemy, *TargetPlayer))
	{
		return StartMoveToPlayer();
	}

	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector EnemyFeet = Movement->GetActorFeetLocation();
	const FVector ToEnemy = EnemyFeet - PlayerFeet;
	const FVector OrbitDirection = ToEnemy.GetSafeNormal2D();
	const double OrbitRadius = FMath::Clamp(ToEnemy.Size2D(), 750.0, 850.0);
	const double MuzzleHeight = MuzzleLocation.Z - EnemyFeet.Z;
	const float Angle = FMath::RandRange(30.f, 100.f) * (FMath::RandBool() ? 1.f : -1.f);
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Navigation)
	{
		for (const float CandidateAngle : {Angle, -Angle})
		{
			const FVector Candidate = PlayerFeet + OrbitDirection.RotateAngleAxis(CandidateAngle, FVector::UpVector) * OrbitRadius;
			FNavLocation Projected;
			if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
			if (IsAimBlockedByWorld(Projected.Location + FVector::UpVector * MuzzleHeight, AimLocation, *Enemy, *TargetPlayer)) continue;

			const EPathFollowingRequestResult::Type Result = MoveToLocation(Projected.Location, 20.f, false, true, false, true, nullptr, false);
			if (Result == EPathFollowingRequestResult::RequestSuccessful)
			{
				// 이동 시 에임 업데이트 적용 안하고 이동 방향으로 몸 돌린다.
				GetPathFollowingComponent()->SetStopMovementOnFinish(true);
				MoveToAttackPositionRequestID = GetCurrentMoveRequestID();
				Movement->bOrientRotationToMovement = true;
				Movement->bUseControllerDesiredRotation = false;
				Enemy->bAimOffsetEnabled = false;
				return true;
			}
		}
	}

	return (!Enemy->bRetryPerfectFire && TryFinishMoveToAttackPosition()) || StartMoveToPlayer();
}

void ATerAssaultRifleWalkerAIController::StopMoveToAttackPosition()
{
	if (IsMovingToAttackPosition()) CancelCombatMovement();
}

// 플레이어에게 MoveTo 요청
bool ATerAssaultRifleWalkerAIController::StartMoveToPlayer()
{
	if (!IsValid(TargetPlayer)) return false;
	
	const FVector PlayerFeetLocation = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	FAIMoveRequest MoveRequest(PlayerFeetLocation);
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetProjectGoalLocation(true);
	MoveRequest.SetAllowPartialPath(false);
	MoveRequest.SetAcceptanceRadius(20.f);
	MoveRequest.SetReachTestIncludesAgentRadius(false);

	FPathFollowingRequestResult Result = MoveTo(MoveRequest);
	if (Result.Code == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(true);
	}
	else
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
		return false;
	}
	
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->bUseControllerDesiredRotation = false;
	Enemy->bAimOffsetEnabled = false;
	
	MoveToAttackPositionRequestID = Result.MoveId;
	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorld()->GetTimerManager().SetTimer(AttackPositionSightTimerHandle, this, &ThisClass::CheckAttackPositionSight, 0.1f, TimerParameters);
	return true;
}

bool ATerAssaultRifleWalkerAIController::TryFinishMoveToAttackPosition()
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	if (FVector::DistSquared2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation()) > FMath::Square(Enemy->LoseSightDistance)) return false;

	FVector MuzzleLocation;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!Enemy->GetMuzzleRay(MuzzleLocation, MuzzleDirection) || !Enemy->GetPlayerAimLocation(AimLocation)) return false;
	if (FVector::DistSquared(MuzzleLocation, AimLocation) > FMath::Square(Enemy->FireRange)) return false;
	if (IsAimBlockedByWorld(MuzzleLocation, AimLocation, *Enemy, *TargetPlayer)) return false;

	CancelCombatMovement();
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFinished);
	return true;
}

void ATerAssaultRifleWalkerAIController::CheckAttackPositionSight()
{
	if (!CanStartCombatMovement() || GetAssaultRifleWalkerCharacter()->IsAttackActive())
	{
		StopMoveToAttackPosition();
		return;
	}
	if (!GetAssaultRifleWalkerCharacter()->bRetryPerfectFire) TryFinishMoveToAttackPosition();
}

// Strafe 시작
bool ATerAssaultRifleWalkerAIController::StartAttackStrafe()
{
	if (!CanStartCombatMovement()) return false;
	CancelCombatMovement();
	bAttackStrafing = true;
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Movement->MaxWalkSpeed = Enemy->StrafeWalkSpeed;
	GetWorld()->GetTimerManager().SetTimer(AttackStrafeSightTimerHandle, this, &ThisClass::CheckAttackStrafeSight, 0.1f, true);
	const bool bMoveStarted = RequestAttackStrafeMove();
	Enemy->bEaseAimOnStrafeEntry = bMoveStarted;
	return bMoveStarted;
}

// Strafe 위치 선택 후 MoveToLocation
bool ATerAssaultRifleWalkerAIController::RequestAttackStrafeMove()
{
	if (!bAttackStrafing || !CanStartCombatMovement()) return false;
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	if (!Enemy->IsAttackActive()) return false;

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	const FVector EnemyFeet = Movement->GetActorFeetLocation();
	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector ToEnemy = EnemyFeet - PlayerFeet;
	const double Distance = ToEnemy.Size2D();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FVector MuzzleLocation;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (Navigation && Distance > UE_SMALL_NUMBER && StrafeDistance > UE_SMALL_NUMBER
		&& Enemy->GetMuzzleRay(MuzzleLocation, MuzzleDirection) && Enemy->GetPlayerAimLocation(AimLocation))
	{
		const FVector OrbitCenter(PlayerFeet.X, PlayerFeet.Y, EnemyFeet.Z);
		const FVector OrbitDirection = ToEnemy.GetSafeNormal2D();
		const double MuzzleHeight = MuzzleLocation.Z - EnemyFeet.Z;
		const float AcceptanceRadius = static_cast<float>(FMath::Min(20.0, StrafeDistance * 0.1));
		
		// 후보 탐색
		for (int32 Try = 0; Try < 3; ++Try)
		{
			const double MaxAngle = FMath::Min(30.0, FMath::RadiansToDegrees(StrafeDistance / Distance));
			const double Angle = FMath::RandBool() ? MaxAngle : -MaxAngle;
			for (const double CandidateAngle : {Angle, -Angle, Angle * 0.5, -Angle * 0.5, Angle * 0.25, -Angle * 0.25})
			{
				const FVector Candidate = OrbitCenter + OrbitDirection.RotateAngleAxis(CandidateAngle, FVector::UpVector) * Distance;
				FNavLocation Projected;
				if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
				if (FVector::DistSquared2D(EnemyFeet, Projected.Location) > FMath::Square(StrafeDistance)) continue;
				if (IsAimBlockedByWorld(Projected.Location + FVector::UpVector * MuzzleHeight, AimLocation, *Enemy, *TargetPlayer)) continue;

				const EPathFollowingRequestResult::Type Result = MoveToLocation(Projected.Location, AcceptanceRadius, false, true, false, true, nullptr, false);
				if (Result == EPathFollowingRequestResult::RequestSuccessful)
				{
					GetPathFollowingComponent()->SetStopMovementOnFinish(false);
					AttackStrafeRequestID = GetCurrentMoveRequestID();
					return true;
				}
			}
		}
	}
	Movement->StopMovementImmediately();
	return false;
}

void ATerAssaultRifleWalkerAIController::CheckAttackStrafeSight()
{
	if (!bAttackStrafing || !CanStartCombatMovement()) return;

	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	UTerGA_AssaultRifleWalkerAttack* AttackGA = Enemy->GetActiveAssaultRifleAttackGA();
	if (!IsValid(AttackGA)) return;

	FVector MuzzleLocation;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!Enemy->GetMuzzleRay(MuzzleLocation, MuzzleDirection) || !Enemy->GetPlayerAimLocation(AimLocation)) return;

	if (IsAimBlockedByWorld(MuzzleLocation, AimLocation, *Enemy, *TargetPlayer))
	{
		AttackGA->AbortAttackGA(true);
	}
}

void ATerAssaultRifleWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	
	if (IsMovingToAttackPosition() && RequestID == MoveToAttackPositionRequestID)
	{
		Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;
		MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
		FTimerManager& TimerManager = GetWorld()->GetTimerManager();
		const bool bWasApproaching = TimerManager.TimerExists(AttackPositionSightTimerHandle);
		TimerManager.ClearTimer(AttackPositionSightTimerHandle);
		if (!CanStartCombatMovement()) return;

		const double Distance = FVector::Dist2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation());
		if (Distance > Enemy->LoseSightDistance)
		{
			BroadcastPlayerLost();
			return;
		}

		const bool bCanFinishMove = Result.IsSuccess() || (!Enemy->bRetryPerfectFire && Result.Code == EPathFollowingResult::Blocked);
		if (bCanFinishMove && TryFinishMoveToAttackPosition()) return;
		
		if (Result.IsSuccess() && !bWasApproaching)
		{
			StartMoveToPlayer();
			return;
		}
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
		return;
	}

	if (AttackStrafeRequestID.IsValid() && RequestID == AttackStrafeRequestID)
	{
		AttackStrafeRequestID = FAIRequestID::InvalidRequest;
		RequestAttackStrafeMove();
	}
}
