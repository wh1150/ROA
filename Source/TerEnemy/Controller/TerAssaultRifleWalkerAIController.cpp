#include "TerAssaultRifleWalkerAIController.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Physics/TerPhysics.h"
#include "TimerManager.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Squad/ARSquad/TerARSquadSubsystem.h"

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
	bFlankMoving = false;

	FTimerManager& Manager = GetWorld()->GetTimerManager();
	Manager.ClearTimer(AttackPositionSightTimerHandle);
	Manager.ClearTimer(AttackStrafeSightTimerHandle);
	Manager.ClearTimer(AttackMoveStuckTimerHandle);
	if (ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter())
	{
		Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
		Enemy->bEaseAimOnStrafeEntry = false;
		if (UTerARSquadSubsystem* Squad = Enemy->GetARSquadSubsystem()) Squad->ClearFlankDestination(Enemy);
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
		// 조준 대상(가려지면 마지막으로 보인 위치)을 따라 벽 너머 플레이어를 향해 돌지 않게 한다.
		const float TargetYaw = bAttackStrafing ? (Enemy->AimTargetWorldLocation - Enemy->GetActorLocation()).Rotation().Yaw : ActorYaw;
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
	// 총알 판정(TraceCombatLine)과 같은 채널로 검사해, 보이는데 총알이 막히거나 가렸는데 계속 조준하는 일이 없게 한다.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleAimObstacle), false, &Enemy);
	QueryParams.AddIgnoredActor(&Player);
	TArray<AActor*> PlayerAttachedActors;
	Player.GetAttachedActors(PlayerAttachedActors, true, true);
	QueryParams.AddIgnoredActors(PlayerAttachedActors);

	FHitResult Hit;
	while (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, TerTraceChannel::Combat, QueryParams))
	{
		AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitActor) || !HitActor->IsA<ATerWalkerCharacter>()) return true;
		QueryParams.AddIgnoredActor(HitActor);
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
	
	const FVector EnemyFeet = Movement->GetActorFeetLocation();
	const double MuzzleHeight = MuzzleLocation.Z - EnemyFeet.Z;
	FVector SightOrigin;
	if (!Enemy->GetSightOrigin(SightOrigin) || IsAimBlockedByWorld(SightOrigin, AimLocation, *Enemy, *TargetPlayer))
	{
		ConsecutiveStationaryAttacks = 0;
		// 모두가 같은 최단 경로로 몰리지 않도록 흩어진 우회 위치를 먼저 시도하고, 없으면 플레이어를 추격한다.
		return StartFlankMove(AimLocation, MuzzleHeight) || StartMoveToPlayer();
	}

	// 지금 자리가 공격하기 괜찮으면 위치 이동 없이 바로 공격한다. 장애물 많은 곳에서 이동끼리 엉켜 공격이 늦어지는 것을 줄인다.
	if (!ShouldRepositionBeforeAttack() && TryFinishMoveToAttackPosition())
	{
		++ConsecutiveStationaryAttacks;
		return true;
	}
	ConsecutiveStationaryAttacks = 0;

	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector ToEnemy = EnemyFeet - PlayerFeet;
	const FVector OrbitDirection = ToEnemy.GetSafeNormal2D();
	const double OrbitRadius = FMath::Clamp(ToEnemy.Size2D(), 750.0, 850.0);
	const float Angle = FMath::RandRange(30.f, 100.f) * (FMath::RandBool() ? 1.f : -1.f);
	TArray<float, TInlineAllocator<8>> CandidateAngles = { Angle, -Angle };
	// 전방 선호를 켰으면 후보 각도를 늘리고, 이번에 정한 구역(전방 / 비전방)의 후보부터 시도한다.
	const TOptional<bool> bPreferFront = Enemy->RollFrontPreference(Enemy->bUseAttackMoveFrontChance, Enemy->AttackMoveFrontChance);
	if (bPreferFront.IsSet())
	{
		for (const float Extra : {30.f, 65.f, 100.f})
		{
			CandidateAngles.Add(Extra);
			CandidateAngles.Add(-Extra);
		}
		CandidateAngles.StableSort([&](const float A, const float B)
		{
			const bool bAMatches = Enemy->IsInPlayerFront(PlayerFeet + OrbitDirection.RotateAngleAxis(A, FVector::UpVector) * OrbitRadius) == bPreferFront.GetValue();
			const bool bBMatches = Enemy->IsInPlayerFront(PlayerFeet + OrbitDirection.RotateAngleAxis(B, FVector::UpVector) * OrbitRadius) == bPreferFront.GetValue();
			return bAMatches && !bBMatches;
		});
	}
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Navigation)
	{
		for (const float CandidateAngle : CandidateAngles)
		{
			const FVector Candidate = PlayerFeet + OrbitDirection.RotateAngleAxis(CandidateAngle, FVector::UpVector) * OrbitRadius;
			FNavLocation Projected;
			if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
			if (IsAimBlockedByWorld(Projected.Location + FVector::UpVector * MuzzleHeight, AimLocation, *Enemy, *TargetPlayer)) continue;
			if (!IsMovePathVisible(Projected.Location, AimLocation, MuzzleHeight)) continue;

			const EPathFollowingRequestResult::Type Result = MoveToLocation(Projected.Location, 20.f, false, true, false, true, nullptr, false);
			if (Result == EPathFollowingRequestResult::RequestSuccessful)
			{
				// 이동 시 에임 업데이트 적용 안하고 이동 방향으로 몸 돌린다.
				GetPathFollowingComponent()->SetStopMovementOnFinish(true);
				MoveToAttackPositionRequestID = GetCurrentMoveRequestID();
				Movement->bOrientRotationToMovement = true;
				Movement->bUseControllerDesiredRotation = false;
				Enemy->bAimOffsetEnabled = false;
				BeginAttackMoveStuckCheck();
				return true;
			}
		}
	}

	return (TryFinishMoveToAttackPosition()) || StartMoveToPlayer();
}

void ATerAssaultRifleWalkerAIController::StopMoveToAttackPosition()
{
	if (IsMovingToAttackPosition()) CancelCombatMovement();
}

// 플레이어에게 MoveTo 요청
bool ATerAssaultRifleWalkerAIController::StartMoveToPlayer()
{
	if (!IsValid(TargetPlayer)) return false;

	bFlankMoving = false;
	if (!StartApproachMove(TargetPlayer->GetCharacterMovement()->GetActorFeetLocation()))
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
		return false;
	}
	return true;
}

bool ATerAssaultRifleWalkerAIController::StartFlankMove(const FVector& AimLocation, double MuzzleHeight)
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!IsValid(Enemy) || !IsValid(TargetPlayer) || !Navigation) return false;

	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector EnemyFeet = Enemy->GetCharacterMovement()->GetActorFeetLocation();
	UTerARSquadSubsystem* Squad = Enemy->GetARSquadSubsystem();
	TArray<FVector> OtherDestinations;
	if (Squad) Squad->GetOtherFlankDestinations(Enemy, OtherDestinations);

	// 플레이어 기준 거리 2단계 × 8방향 후보. 시작 각도를 흔들어 매번 같은 자리를 고르지 않게 한다.
	constexpr double Radii[] = { 700.0, 1100.0 };
	constexpr int32 DirectionCount = 8;
	// 플레이어가 조금 움직여도 계속 보이는 자리인지 확인할 플레이어 주변 지점
	static const FVector RobustnessOffsets[] = { FVector(200.0, 0.0, 0.0), FVector(-200.0, 0.0, 0.0), FVector(0.0, 200.0, 0.0), FVector(0.0, -200.0, 0.0) };
	const float AngleOffset = FMath::FRandRange(0.f, 360.f / DirectionCount);
	const TOptional<bool> bPreferFront = Enemy->RollFrontPreference(Enemy->bUseHiddenRepositionFrontChance, Enemy->HiddenRepositionFrontChance);

	bool bFound = false;
	double BestScore = -UE_DOUBLE_BIG_NUMBER;
	FVector BestLocation = FVector::ZeroVector;
	for (const double Radius : Radii)
	{
		for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
		{
			const float Angle = AngleOffset + Direction * 360.f / DirectionCount;
			const FVector Candidate = PlayerFeet + FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector) * Radius;
			FNavLocation Projected;
			if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
			const FVector CandidateEye = Projected.Location + FVector::UpVector * MuzzleHeight;
			if (IsAimBlockedByWorld(CandidateEye, AimLocation, *Enemy, *TargetPlayer)) continue;

			const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), EnemyFeet, Projected.Location, Enemy);
			if (!IsValid(Path) || !Path->IsValid() || Path->IsPartial()) continue;

			int32 VisibleCount = 0;
			for (const FVector& Offset : RobustnessOffsets)
			{
				if (!IsAimBlockedByWorld(CandidateEye, AimLocation + Offset, *Enemy, *TargetPlayer)) ++VisibleCount;
			}

			// 다른 개체가 예약한 목적지와 플레이어 기준 각도가 멀수록 높게 친다. 90도 이상이면 같은 점수.
			const FVector ToCandidate = (Projected.Location - PlayerFeet).GetSafeNormal2D();
			double MinSeparation = 180.0;
			for (const FVector& Other : OtherDestinations)
			{
				const FVector ToOther = (Other - PlayerFeet).GetSafeNormal2D();
				MinSeparation = FMath::Min(MinSeparation, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ToCandidate, ToOther), -1.0, 1.0))));
			}

			double Score = VisibleCount / 4.0 + FMath::Min(MinSeparation, 90.0) / 90.0 - 0.5 * Path->GetPathLength() / 1500.0;
			// 전방 선호를 켰으면 이번에 정한 구역(전방 / 비전방)의 후보에 가산점을 준다.
			if (bPreferFront.IsSet() && Enemy->IsInPlayerFront(Projected.Location) == bPreferFront.GetValue()) Score += 1.0;
			if (Score > BestScore)
			{
				BestScore = Score;
				BestLocation = Projected.Location;
				bFound = true;
			}
		}
	}

	if (!bFound || !StartApproachMove(BestLocation)) return false;
	bFlankMoving = true;
	if (Squad) Squad->ReserveFlankDestination(Enemy, BestLocation);
	return true;
}

bool ATerAssaultRifleWalkerAIController::StartApproachMove(const FVector& Goal)
{
	FAIMoveRequest MoveRequest(Goal);
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetProjectGoalLocation(true);
	MoveRequest.SetAllowPartialPath(false);
	MoveRequest.SetAcceptanceRadius(20.f);
	MoveRequest.SetReachTestIncludesAgentRadius(false);

	FPathFollowingRequestResult Result = MoveTo(MoveRequest);
	if (Result.Code != EPathFollowingRequestResult::RequestSuccessful) return false;
	GetPathFollowingComponent()->SetStopMovementOnFinish(true);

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
	BeginAttackMoveStuckCheck();
	return true;
}

bool ATerAssaultRifleWalkerAIController::ShouldRepositionBeforeAttack() const
{
	const ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	constexpr double MinAttackDistance = 500.0;
	constexpr double MaxAttackDistance = 1500.0;
	constexpr double CrowdedDistance = 300.0;
	constexpr int32 MaxStationaryAttacks = 2;
	constexpr float RepositionChance = 0.35f;

	// 교전 거리를 벗어났으면 옮긴다.
	const double Distance = FVector::Dist2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation());
	if (Distance < MinAttackDistance || Distance > MaxAttackDistance) return true;

	// 장애물 없는 곳에서도 자리를 바꾸도록 연속 정지 공격 수와 확률로 옮긴다.
	if (ConsecutiveStationaryAttacks >= MaxStationaryAttacks || FMath::FRand() < RepositionChance) return true;

	// 교전 중인 다른 Walker와 붙어 있으면 흩어지도록 옮긴다.
	for (const UTerWalkerSquadSubsystem* Squad : GetWorld()->GetSubsystemArrayCopy<UTerWalkerSquadSubsystem>())
	{
		for (const ATerWalkerCharacter* Other : Squad->GetMembers())
		{
			if (!IsValid(Other) || Other == Enemy || !Other->CombatComponent || Other->CombatComponent->IsDead()) continue;
			if (FVector::DistSquared2D(Other->GetActorLocation(), Enemy->GetActorLocation()) < FMath::Square(CrowdedDistance)) return true;
		}
	}
	return false;
}

void ATerAssaultRifleWalkerAIController::BeginAttackMoveStuckCheck()
{
	AttackMoveProgressLocation = GetAssaultRifleWalkerCharacter()->GetActorLocation();
	AttackMoveProgressTime = GetWorld()->GetTimeSeconds();
	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorld()->GetTimerManager().SetTimer(AttackMoveStuckTimerHandle, this, &ThisClass::CheckAttackMoveStuck, 0.2f, TimerParameters);
}

void ATerAssaultRifleWalkerAIController::CheckAttackMoveStuck()
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	if (!IsMovingToAttackPosition() || !IsValid(Enemy))
	{
		GetWorld()->GetTimerManager().ClearTimer(AttackMoveStuckTimerHandle);
		return;
	}

	constexpr double ProgressDistance = 50.0;
	constexpr double StuckDuration = 1.0;
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Location = Enemy->GetActorLocation();
	// 피격 등으로 이동할 수 없는 동안은 막힘으로 보지 않는다.
	if (!CanStartCombatMovement() || FVector::DistSquared2D(Location, AttackMoveProgressLocation) > FMath::Square(ProgressDistance))
	{
		AttackMoveProgressLocation = Location;
		AttackMoveProgressTime = Now;
		return;
	}
	if (Now - AttackMoveProgressTime < StuckDuration) return;

	// 막혔으면 지금 자리에서 공격할 수 있을 때 공격하고, 아니면 이동을 다시 고르게 한다.
	if (TryFinishMoveToAttackPosition()) return;
	CancelCombatMovement();
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MoveToAttackPositionFailed);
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
	FVector SightOrigin;
	if (!Enemy->GetSightOrigin(SightOrigin) || IsAimBlockedByWorld(SightOrigin, AimLocation, *Enemy, *TargetPlayer)) return false;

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

	// 우회 중에는 모서리 근처처럼 플레이어와 너무 가까운 곳에서 멈추지 않고 목적지 쪽으로 계속 간다.
	constexpr double FlankMinFinishDistance = 600.0;
	if (bFlankMoving && FVector::DistSquared2D(GetAssaultRifleWalkerCharacter()->GetActorLocation(), TargetPlayer->GetActorLocation()) < FMath::Square(FlankMinFinishDistance)) return;
	TryFinishMoveToAttackPosition();
}

// Strafe 시작
bool ATerAssaultRifleWalkerAIController::StartAttackStrafe()
{
	if (!CanStartCombatMovement()) return false;
	CancelCombatMovement();
	bAttackStrafing = true;
	AttackStrafeBlockedStartTime = -1.0;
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
		
		// 전방 선호를 켰으면 이번에 정한 구역(전방 / 비전방) 쪽으로 가는 방향을 먼저 시도한다.
		const TOptional<bool> bPreferFront = Enemy->RollFrontPreference(Enemy->bUseAttackMoveFrontChance, Enemy->AttackMoveFrontChance);

		// 후보 탐색
		for (int32 Try = 0; Try < 3; ++Try)
		{
			const double MaxAngle = FMath::Min(30.0, FMath::RadiansToDegrees(StrafeDistance / Distance));
			double Angle = FMath::RandBool() ? MaxAngle : -MaxAngle;
			if (bPreferFront.IsSet())
			{
				// 양쪽 끝 후보 중 플레이어 카메라 방향과의 각도가 원하는 쪽(전방이면 작은 쪽, 비전방이면 큰 쪽)을 먼저 둔다.
				const FVector Forward = FRotator(0.f, TargetPlayer->GetControlRotation().Yaw, 0.f).Vector();
				const double PositiveDot = FVector::DotProduct(Forward, OrbitDirection.RotateAngleAxis(MaxAngle, FVector::UpVector));
				const double NegativeDot = FVector::DotProduct(Forward, OrbitDirection.RotateAngleAxis(-MaxAngle, FVector::UpVector));
				const bool bPositiveCloserToFront = PositiveDot >= NegativeDot;
				Angle = bPositiveCloserToFront == bPreferFront.GetValue() ? MaxAngle : -MaxAngle;
			}
			for (const double CandidateAngle : {Angle, -Angle, Angle * 0.5, -Angle * 0.5, Angle * 0.25, -Angle * 0.25})
			{
				const FVector Candidate = OrbitCenter + OrbitDirection.RotateAngleAxis(CandidateAngle, FVector::UpVector) * Distance;
				FNavLocation Projected;
				if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
				if (FVector::DistSquared2D(EnemyFeet, Projected.Location) > FMath::Square(StrafeDistance)) continue;
				if (IsAimBlockedByWorld(Projected.Location + FVector::UpVector * MuzzleHeight, AimLocation, *Enemy, *TargetPlayer)) continue;
				if (!IsMovePathVisible(Projected.Location, AimLocation, MuzzleHeight)) continue;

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

bool ATerAssaultRifleWalkerAIController::IsMovePathVisible(const FVector& Destination, const FVector& AimLocation, double MuzzleHeight) const
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	if (!IsValid(Enemy) || !IsValid(TargetPlayer)) return false;

	const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),
		Enemy->GetCharacterMovement()->GetActorFeetLocation(), Destination, Enemy);
	if (!IsValid(Path) || !Path->IsValid() || Path->PathPoints.Num() < 2) return false;

	// 경로 선분을 일정 간격으로 나눠 각 지점의 총구 높이에서 플레이어 시야를 확인한다. 마지막 지점이 목적지다.
	constexpr double SampleSpacing = 150.0;
	for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
	{
		const FVector& SegmentStart = Path->PathPoints[Index - 1];
		const FVector& SegmentEnd = Path->PathPoints[Index];
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist(SegmentStart, SegmentEnd) / SampleSpacing));
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const FVector Sample = FMath::Lerp(SegmentStart, SegmentEnd, static_cast<double>(Step) / Steps) + FVector::UpVector * MuzzleHeight;
			if (IsAimBlockedByWorld(Sample, AimLocation, *Enemy, *TargetPlayer)) return false;
		}
	}
	return true;
}

void ATerAssaultRifleWalkerAIController::CheckAttackStrafeSight()
{
	if (!bAttackStrafing || !CanStartCombatMovement()) return;

	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	UTerGA_AssaultRifleWalkerAttack* AttackGA = Enemy->GetActiveAssaultRifleAttackGA();
	if (!IsValid(AttackGA)) return;

	FVector SightOrigin;
	FVector AimLocation;
	if (!Enemy->GetSightOrigin(SightOrigin) || !Enemy->GetPlayerAimLocation(AimLocation)) return;

	if (!IsAimBlockedByWorld(SightOrigin, AimLocation, *Enemy, *TargetPlayer))
	{
		AttackStrafeBlockedStartTime = -1.0;
		return;
	}

	// 모서리에서 잠깐 가려질 때마다 공격을 취소하면 이동과 공격을 반복하므로, 계속 가려졌을 때만 취소한다.
	constexpr double StrafeSightLossTolerance = 1.0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (AttackStrafeBlockedStartTime < 0.0)
	{
		AttackStrafeBlockedStartTime = Now;
	}
	else if (Now - AttackStrafeBlockedStartTime >= StrafeSightLossTolerance)
	{
		AttackGA->AbortForSightLoss();
	}
}

void ATerAssaultRifleWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	ATerAssaultRifleWalkerCharacter* Enemy = GetAssaultRifleWalkerCharacter();
	
	if (IsMovingToAttackPosition() && RequestID == MoveToAttackPositionRequestID)
	{
		Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;
		MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
		bFlankMoving = false;
		if (UTerARSquadSubsystem* Squad = Enemy->GetARSquadSubsystem()) Squad->ClearFlankDestination(Enemy);
		FTimerManager& TimerManager = GetWorld()->GetTimerManager();
		const bool bWasApproaching = TimerManager.TimerExists(AttackPositionSightTimerHandle);
		TimerManager.ClearTimer(AttackPositionSightTimerHandle);
		TimerManager.ClearTimer(AttackMoveStuckTimerHandle);
		if (!CanStartCombatMovement()) return;

		const double Distance = FVector::Dist2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation());
		if (ShouldLosePlayer(Distance, Enemy->LoseSightDistance))
		{
			BroadcastPlayerLost();
			return;
		}

		const bool bCanFinishMove = Result.IsSuccess() || Result.Code == EPathFollowingResult::Blocked;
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
