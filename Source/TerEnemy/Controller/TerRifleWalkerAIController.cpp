#include "TerRifleWalkerAIController.h"
#include "Ability/TerGA_RifleWalkerAttack.h"
#include "Character/TerRifleWalkerCharacter.h"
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

ATerRifleWalkerAIController::ATerRifleWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void ATerRifleWalkerAIController::CancelCombatMovement()
{
	MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
	AttackStrafeRequestID = FAIRequestID::InvalidRequest;
	AimRepositionRequestID = FAIRequestID::InvalidRequest;
	bAttackStrafing = false;
	GetWorld()->GetTimerManager().ClearTimer(AttackPositionSightTimerHandle);
	if (ATerRifleWalkerCharacter* Enemy = GetRifleEnemy())
	{
		Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
	}
	Super::CancelCombatMovement();
}

bool ATerRifleWalkerAIController::CanStartCombatMovement() const
{
	const ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	return IsValid(Enemy) && IsValid(TargetPlayer) && !Enemy->bPlayerDead
		&& !Enemy->CombatComponent->IsReacting() && !Enemy->CombatComponent->IsDead();
}

void ATerRifleWalkerAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	Super::UpdateControlRotation(DeltaTime, bUpdatePawn && !bAttackStrafing);
	if (!IsValid(Enemy)) return;

	if (bUpdatePawn && Enemy->bAimOffsetEnabled && CanStartCombatMovement())
	{
		// 이동 방향과 무관하게 하체는 현재 방향에서 최단 경로로 플레이어를 바라본다. 상체의 월드 조준은 유지하고,
		// 하체와의 비틀림은 MaxAimTwist로 제한해 플레이어가 조준 뒤로 돌아가도 AO가 뒤쪽 경계를 넘어 뒤집히지 않게 한다.
		const float ActorYaw = Enemy->GetActorRotation().Yaw;
		const float AimYaw = Enemy->AimWorldRotation.Yaw;
		const float TargetYaw = bAttackStrafing ? (TargetPlayer->GetActorLocation() - Enemy->GetActorLocation()).Rotation().Yaw : ActorYaw;
		const float Twist = FMath::FindDeltaAngleDegrees(AimYaw, ActorYaw) + FMath::FindDeltaAngleDegrees(ActorYaw, TargetYaw);
		const float NewYaw = AimYaw + FMath::Clamp(Twist, -Enemy->MaxAimTwist, Enemy->MaxAimTwist);
		const float NextYaw = FMath::FixedTurn(ActorYaw, NewYaw, Enemy->DefaultTurnRate * DeltaTime);
		Enemy->SetActorRotation(FRotator(0.f, FRotator::NormalizeAxis(NextYaw), 0.f));
	}
	if (Enemy->bAimOffsetEnabled) Enemy->UpdateAimOffset();
}

ATerRifleWalkerCharacter* ATerRifleWalkerAIController::GetRifleEnemy() const
{
	return Cast<ATerRifleWalkerCharacter>(ControlledEnemy);
}

bool ATerRifleWalkerAIController::IsAimBlockedByWorld(const FVector& Start, const FVector& End, const ATerRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const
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

bool ATerRifleWalkerAIController::StartMoveToAttackPosition()
{
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	if (!CanStartCombatMovement() || Enemy->IsAttackActive()) return false;
	CancelCombatMovement();

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = true;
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
		return StartAttackPositionApproach();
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
				GetPathFollowingComponent()->SetStopMovementOnFinish(true);
				MoveToAttackPositionRequestID = GetCurrentMoveRequestID();
				return true;
			}
		}
	}

	return TryFinishMoveToAttackPosition() || StartAttackPositionApproach();
}

void ATerRifleWalkerAIController::StopMoveToAttackPosition()
{
	if (MoveToAttackPositionRequestID.IsValid()) CancelCombatMovement();
}

bool ATerRifleWalkerAIController::StartAttackPositionApproach()
{
	const FPathFollowingRequestResult Result = MoveTowardsPlayerPosition();
	if (Result.Code != EPathFollowingRequestResult::RequestSuccessful)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
		return false;
	}

	MoveToAttackPositionRequestID = Result.MoveId;
	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorld()->GetTimerManager().SetTimer(AttackPositionSightTimerHandle, this, &ThisClass::CheckAttackPositionSight, 0.1f, TimerParameters);
	return true;
}

bool ATerRifleWalkerAIController::TryFinishMoveToAttackPosition()
{
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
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

void ATerRifleWalkerAIController::CheckAttackPositionSight()
{
	if (!CanStartCombatMovement() || GetRifleEnemy()->IsAttackActive())
	{
		StopMoveToAttackPosition();
		return;
	}
	TryFinishMoveToAttackPosition();
}

// Strafe 시작
bool ATerRifleWalkerAIController::StartAttackStrafe()
{
	if (!CanStartCombatMovement()) return false;
	CancelCombatMovement();
	bAttackStrafing = true;
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Movement->MaxWalkSpeed = Enemy->StrafeWalkSpeed;
	return RequestAttackStrafeMove();
}

// 조준 중 장애물 있을 때 플레이어를 향해 이동 요청.
bool ATerRifleWalkerAIController::StartAimReposition()
{
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	if (!CanStartCombatMovement() || !Enemy->IsAttackActive()) return false;

	Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->DefaultWalkSpeed;

	const FPathFollowingRequestResult Result = MoveTowardsPlayerPosition();
	if (Result.Code != EPathFollowingRequestResult::RequestSuccessful) return false;

	AimRepositionRequestID = Result.MoveId;
	return true;
}

// 플레이어에게 MoveTo 요청
FPathFollowingRequestResult ATerRifleWalkerAIController::MoveTowardsPlayerPosition()
{
	FPathFollowingRequestResult Result;
	if (!IsValid(TargetPlayer)) return Result;
	const FVector PlayerFeetLocation = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	FAIMoveRequest MoveRequest(PlayerFeetLocation);
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetProjectGoalLocation(true);
	MoveRequest.SetAllowPartialPath(false);
	MoveRequest.SetAcceptanceRadius(20.f);
	MoveRequest.SetReachTestIncludesAgentRadius(false);

	Result = MoveTo(MoveRequest);
	if (Result.Code == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(true);
	}
	return Result;
}

// Strafe 위치 선택 후 MoveToLocation
bool ATerRifleWalkerAIController::RequestAttackStrafeMove()
{
	if (!bAttackStrafing || !CanStartCombatMovement()) return false;
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	if (!Enemy->IsAttackActive()) return false;

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	const FVector EnemyFeet = Movement->GetActorFeetLocation();
	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector ToEnemy = EnemyFeet - PlayerFeet;
	const double Distance = ToEnemy.Size2D();
	const double StrafeDistance = Enemy->StrafeWalkSpeed;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FVector MuzzleLocation;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (Navigation && Distance > UE_SMALL_NUMBER && StrafeDistance > UE_SMALL_NUMBER
		&& Enemy->GetMuzzleRay(MuzzleLocation, MuzzleDirection) && Enemy->GetPlayerAimLocation(AimLocation))
	{
		const FVector OrbitCenter(PlayerFeet.X, PlayerFeet.Y, EnemyFeet.Z);
		const FVector OrbitDirection = ToEnemy.GetSafeNormal2D();
		const double MaxAngle = FMath::Min(30.0, FMath::RadiansToDegrees(StrafeDistance / Distance));
		const double Angle = FMath::RandBool() ? MaxAngle : -MaxAngle;
		const double MuzzleHeight = MuzzleLocation.Z - EnemyFeet.Z;
		const float AcceptanceRadius = static_cast<float>(FMath::Min(20.0, StrafeDistance * 0.1));
		
		// 후보 탐색
		for (const double CandidateAngle : {Angle, -Angle, Angle * 0.5, -Angle * 0.5})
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
	Movement->StopMovementImmediately();
	return false;
}

void ATerRifleWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	ATerRifleWalkerCharacter* Enemy = GetRifleEnemy();
	
	// Reposition 종료 시 기존 행동 재개
	if (AimRepositionRequestID.IsValid() && RequestID == AimRepositionRequestID)
	{
		AimRepositionRequestID = FAIRequestID::InvalidRequest;
		if (UTerGA_RifleWalkerAttack* AttackGA = IsValid(Enemy) ? Enemy->GetActiveRifleAttackGA() : nullptr)
		{
			AttackGA->OnAimRepositionFinished(Result.IsSuccess() || Result.Code == EPathFollowingResult::Blocked);
		}
		return;
	}
	
	if (MoveToAttackPositionRequestID.IsValid() && RequestID == MoveToAttackPositionRequestID)
	{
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

		if ((Result.IsSuccess() || Result.Code == EPathFollowingResult::Blocked) && TryFinishMoveToAttackPosition()) return;
		if (Result.IsSuccess() && !bWasApproaching)
		{
			StartAttackPositionApproach();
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
