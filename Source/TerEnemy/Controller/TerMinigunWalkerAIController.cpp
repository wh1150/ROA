#include "TerMinigunWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "Character/TerMinigunWalkerCharacter.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "TimerManager.h"

namespace TerMinigunAIPrivate
{
	constexpr float CheckInterval = 0.1f;
	constexpr double ApproachRetryDelay = 0.5;
	constexpr float ApproachAcceptanceRadius = 300.f;
	constexpr float RepositionAcceptanceRadius = 20.f;
	constexpr double MaxRepositionAngle = 60.0;
}

ATerMinigunWalkerAIController::ATerMinigunWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

ATerMinigunWalkerCharacter* ATerMinigunWalkerAIController::GetMinigunEnemy() const
{
	return Cast<ATerMinigunWalkerCharacter>(ControlledEnemy);
}

void ATerMinigunWalkerAIController::OnPossess(APawn* InPawn)
{
	// 감지 거리를 미니건 값으로 바꾼 뒤 부모가 시야 감지를 켠다.
	if (IsValid(SightConfig) && IsValid(AIPerception))
	{
		SightConfig->SightRadius = DetectRadius;
		SightConfig->LoseSightRadius = FMath::Max(LoseDetectRadius, DetectRadius);
		AIPerception->ConfigureSense(*SightConfig);
	}
	Super::OnPossess(InPawn);
}

void ATerMinigunWalkerAIController::CancelCombatMovement()
{
	// 요청 ID 를 먼저 지워 StopMovement 의 완료 콜백이 다음 동작을 시작하지 않게 한다.
	PatrolRequestID = FAIRequestID::InvalidRequest;
	ApproachRequestID = FAIRequestID::InvalidRequest;
	RepositionRequestID = FAIRequestID::InvalidRequest;
	bPatrolling = false;
	bFirePositionReached = false;
	bFacePlayerWhileMoving = false;

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(PatrolWaitTimerHandle);
		TimerManager.ClearTimer(FirePositionTimerHandle);
		TimerManager.ClearTimer(RepositionTimeoutHandle);
	}

	if (ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy())
	{
		UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		Movement->MaxWalkSpeed = Enemy->DefaultWalkSpeed;
	}
	Super::CancelCombatMovement();
}

// 이동 방향으로 몸을 돌릴지, 플레이어를 보며(초점) 걸을지
void ATerMinigunWalkerAIController::SetMoveFacing(bool bFacePlayer, float Speed)
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy)) return;

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = !bFacePlayer;
	// 플레이어를 볼 때의 몸 회전은 UpdateControlRotation 이 걷는 동안에만 켠다(제자리 회전은 Turn 몽타주).
	Movement->bUseControllerDesiredRotation = false;
	bFacePlayerWhileMoving = bFacePlayer;
	Movement->MaxWalkSpeed = Speed;
	if (bFacePlayer && IsValid(TargetPlayer)) SetFocus(TargetPlayer, EAIFocusPriority::Gameplay);
}

void ATerMinigunWalkerAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	Super::UpdateControlRotation(DeltaTime, bUpdatePawn);

	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy)) return;

	const bool bMoving = Enemy->GetVelocity().SizeSquared2D() > FMath::Square(10.f);
	if (bMoving) Enemy->CancelTrackTurnForMove();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	if (bFacePlayerWhileMoving)
	{
		Movement->bUseControllerDesiredRotation = bMoving;
	}
	// 걷는 동안의 몸 회전(플레이어 보기·이동 방향 보기)은 걷기 시작부터 MoveTurnRampTime 에 걸쳐 0 → MoveTurnRate 로 올린다.
	// 걸음이 시작되는 프레임에 바로 최고 속도로 돌면, 몸이 플레이어에서 조금만 어긋나 있어도 걷기 시작과 함께 몸이 휙 돈다.
	const bool bMoveTurning = bMoving && (Movement->bUseControllerDesiredRotation || Movement->bOrientRotationToMovement);
	MoveTurnBlend = bMoveTurning ? FMath::Min(1.f, MoveTurnBlend + DeltaTime / FMath::Max(Enemy->MoveTurnRampTime, KINDA_SMALL_NUMBER)) : 0.f;
	Movement->RotationRate = FRotator(0.f, Enemy->MoveTurnRate * FMath::SmoothStep(0.f, 1.f, MoveTurnBlend), 0.f);
	// 컨트롤러 틱은 이동(CMC)·애님 갱신보다 먼저 돈다. 여기서 이번 프레임 몸 회전(Turn)을 먼저 적용하고
	// 그 몸 방향으로 AO 값을 계산해, 애님이 같은 프레임 몸 방향 기준 AO 를 쓰게 한다.
	Enemy->UpdateDrivenTurn(DeltaTime);
	// 사격 GA 중(예열·사격)에는 이 경로로 몸을 돌리지 않는다. 사격 중 회전은 GA 가 하체 Turn 으로 한다.
	Enemy->UpdateTargetTracking(DeltaTime, !bMoving && !Enemy->IsAttackActive());
	Enemy->UpdateAnimAim(DeltaTime);
}

// ---------------- 순찰 ----------------

void ATerMinigunWalkerAIController::StartPatrol()
{
	CancelCombatMovement();
	bPatrolling = true;
	RequestPatrolMove();
}

void ATerMinigunWalkerAIController::StopPatrol()
{
	if (bPatrolling || PatrolRequestID.IsValid()) CancelCombatMovement();
}

void ATerMinigunWalkerAIController::RequestPatrolMove()
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!bPatrolling || !IsValid(Enemy) || PatrolRadius <= 0.f || Enemy->CombatComponent->IsDead()) return;

	if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		for (int32 Try = 0; Try < 6; ++Try)
		{
			FNavLocation Point;
			if (!Navigation->GetRandomReachablePointInRadius(Enemy->HomeLocation, PatrolRadius, Point)) break;
			if (FVector::DistSquared2D(Point.Location, Enemy->GetActorLocation()) < FMath::Square(PatrolMinStep)) continue;

			if (MoveToLocation(Point.Location, 30.f, false, true, true, false, nullptr, false) == EPathFollowingRequestResult::RequestSuccessful)
			{
				PatrolRequestID = GetCurrentMoveRequestID();
				GetPathFollowingComponent()->SetStopMovementOnFinish(true);
				SetMoveFacing(false, Enemy->DefaultWalkSpeed);
				return;
			}
		}
	}

	// 갈 곳을 못 찾으면 잠시 서 있다가 다시 고른다.
	GetWorldTimerManager().SetTimer(PatrolWaitTimerHandle, this, &ThisClass::RequestPatrolMove, FMath::Max(0.5f, PatrolWaitMax), false);
}

// ---------------- 사격 위치 ----------------

void ATerMinigunWalkerAIController::StartMoveToFirePosition()
{
	CancelCombatMovement();
	NextApproachRequestTime = 0.0;
	// 인식 중에는 서 있든 걷든 몸(상체)이 플레이어를 향한다. 걷는 방향은 블렌드 스페이스가 맞춘다.
	if (ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy()) SetMoveFacing(true, Enemy->DefaultWalkSpeed);
	CheckFirePosition();
	if (bFirePositionReached) return;

	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorldTimerManager().SetTimer(FirePositionTimerHandle, this, &ThisClass::CheckFirePosition, TerMinigunAIPrivate::CheckInterval, TimerParameters);
}

void ATerMinigunWalkerAIController::StopMoveToFirePosition()
{
	if (ApproachRequestID.IsValid() || GetWorldTimerManager().IsTimerActive(FirePositionTimerHandle)) CancelCombatMovement();
	bFirePositionReached = false;
}

bool ATerMinigunWalkerAIController::CanFireFromHere() const
{
	const ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy) || !IsValid(TargetPlayer)) return false;
	if (FVector::DistSquared(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation()) > FMath::Square(Enemy->FireRange)) return false;
	return Enemy->CanSeeTarget();
}

void ATerMinigunWalkerAIController::CheckFirePosition()
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy) || !IsValid(TargetPlayer) || Enemy->CombatComponent->IsDead()) return;

	// 플레이어 사망 뒤에는 제자리에서 복귀 요청(3초 뒤)을 기다린다.
	// 인식하면 먼저 제자리에서 총을 든다(UpdateTargetTracking). 다 든 뒤에 걷거나 쏜다.
	if (Enemy->bPlayerDead || Enemy->CombatComponent->IsReacting() || Enemy->IsShoving() || !Enemy->IsWeaponReady()) return;

	if (FVector::DistSquared2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation()) > FMath::Square(LoseTargetDistance))
	{
		GetWorldTimerManager().ClearTimer(FirePositionTimerHandle);
		BroadcastPlayerLost();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (CanFireFromHere())
	{
		if (ApproachRequestID.IsValid())
		{
			ApproachRequestID = FAIRequestID::InvalidRequest;
			StopMovement();
		}
		if (Enemy->IsReadyToFire())
		{
			// 멈추는 것은 사격할 때뿐이다.
			if (IsRepositioning())
			{
				RepositionRequestID = FAIRequestID::InvalidRequest;
				GetWorldTimerManager().ClearTimer(RepositionTimeoutHandle);
				StopMovement();
			}
			bFirePositionReached = true;
			GetWorldTimerManager().ClearTimer(FirePositionTimerHandle);
			return;
		}
		// 사격 직후 쉬는 시간: 서 있지 않고 플레이어를 보며 둘레를 옆으로 걷는다.
		if (!IsRepositioning() && Now >= NextStrafeRequestTime && !RequestOrbitMove(Enemy->FireRepositionDistance.X, Enemy->FireRepositionDistance.Y))
		{
			NextStrafeRequestTime = Now + TerMinigunAIPrivate::ApproachRetryDelay;
		}
		return;
	}

	if (ApproachRequestID.IsValid() || Now < NextApproachRequestTime) return;
	if (!StartApproachMove()) NextApproachRequestTime = Now + TerMinigunAIPrivate::ApproachRetryDelay;
}

// 플레이어(움직이는 목표)를 향해 걷는다. 쏠 수 있는 자리가 되면 CheckFirePosition 이 멈춘다.
bool ATerMinigunWalkerAIController::StartApproachMove()
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy) || !IsValid(TargetPlayer)) return false;

	FAIMoveRequest MoveRequest(TargetPlayer.Get());
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetAllowPartialPath(true);
	MoveRequest.SetAcceptanceRadius(TerMinigunAIPrivate::ApproachAcceptanceRadius);

	const FPathFollowingRequestResult Result = MoveTo(MoveRequest);
	if (Result.Code == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		NextApproachRequestTime = GetWorld()->GetTimeSeconds() + TerMinigunAIPrivate::ApproachRetryDelay;
		return true;
	}
	if (Result.Code != EPathFollowingRequestResult::RequestSuccessful) return false;

	ApproachRequestID = Result.MoveId;
	GetPathFollowingComponent()->SetStopMovementOnFinish(true);
	SetMoveFacing(true, Enemy->DefaultWalkSpeed);
	return true;
}

// ---------------- 옆 이동 ----------------

void ATerMinigunWalkerAIController::StartReposition(float MinDistance, float MaxDistance)
{
	CancelCombatMovement();
	StrafeSide = FMath::RandBool() ? 1.0 : -1.0;
	RequestOrbitMove(MinDistance, MaxDistance);
}

// 플레이어를 중심으로 지금 거리를 유지한 채 StrafeSide 쪽(막히면 반대쪽)으로 옆걸음한다. 출발하면 true.
bool ATerMinigunWalkerAIController::RequestOrbitMove(float MinDistance, float MaxDistance)
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!IsValid(Enemy) || !IsValid(TargetPlayer) || !Navigation || Enemy->bPlayerDead || Enemy->IsShoving() || MaxDistance <= 0.f) return false;
	// 갈 곳이 없어 제자리에 있더라도 플레이어를 바라본다.
	SetMoveFacing(true, Enemy->StrafeWalkSpeed);

	const FVector EnemyFeet = Enemy->GetCharacterMovement()->GetActorFeetLocation();
	const FVector PlayerFeet = TargetPlayer->GetCharacterMovement()->GetActorFeetLocation();
	const FVector ToEnemy = EnemyFeet - PlayerFeet;
	const double Radius = ToEnemy.Size2D();
	if (Radius < 1.0) return false;

	const FVector OrbitCenter(PlayerFeet.X, PlayerFeet.Y, EnemyFeet.Z);
	const FVector OrbitDirection = ToEnemy.GetSafeNormal2D();

	// 새 자리에서 총구 높이로 플레이어가 보이는지 확인한다(지금 자세 총구 기준).
	FVector MuzzleStart;
	FVector MuzzleDirection;
	FVector AimLocation;
	const bool bCheckSight = Enemy->GetMuzzleRay(MuzzleStart, MuzzleDirection) && Enemy->GetPlayerAimLocation(AimLocation);
	const double MuzzleHeight = bCheckSight ? MuzzleStart.Z - EnemyFeet.Z : 0.0;

	const double Step = FMath::FRandRange(MinDistance, FMath::Max(MinDistance, MaxDistance));
	const double Side = StrafeSide;
	for (const double Scale : {1.0, 0.6, -1.0, -0.6})
	{
		// 호의 길이 → 플레이어 기준 각도
		const double Angle = FMath::Clamp(FMath::RadiansToDegrees(Step * Scale * Side / Radius),
			-TerMinigunAIPrivate::MaxRepositionAngle, TerMinigunAIPrivate::MaxRepositionAngle);
		const FVector Candidate = OrbitCenter + OrbitDirection.RotateAngleAxis(Angle, FVector::UpVector) * Radius;

		FNavLocation Projected;
		if (!Navigation->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, &Enemy->GetNavAgentPropertiesRef())) continue;
		if (FVector::DistSquared2D(EnemyFeet, Projected.Location) < FMath::Square(MinDistance * 0.5)) continue;
		if (bCheckSight && Enemy->IsAimBlockedByWorld(Projected.Location + FVector::UpVector * MuzzleHeight, AimLocation, *TargetPlayer)) continue;

		if (MoveToLocation(Projected.Location, TerMinigunAIPrivate::RepositionAcceptanceRadius, false, true, false, true, nullptr, false)
			!= EPathFollowingRequestResult::RequestSuccessful) continue;

		RepositionRequestID = GetCurrentMoveRequestID();
		GetPathFollowingComponent()->SetStopMovementOnFinish(true);
		SetMoveFacing(true, Enemy->StrafeWalkSpeed);
		// 반대쪽으로 갔으면 다음 옆걸음도 그쪽으로 이어 간다(제자리 왕복 방지).
		if (Scale < 0.0) StrafeSide = -StrafeSide;

		// 길이 막혀 오래 걸리면 이 옆걸음만 그만둔다(사격 위치 확인은 계속).
		const float Timeout = static_cast<float>(Step / FMath::Max(1.f, Enemy->StrafeWalkSpeed)) * 2.f + 1.f;
		FTimerDelegate TimeoutDelegate;
		TimeoutDelegate.BindWeakLambda(this, [this]()
		{
			if (!IsRepositioning()) return;
			RepositionRequestID = FAIRequestID::InvalidRequest;
			StopMovement();
		});
		GetWorldTimerManager().SetTimer(RepositionTimeoutHandle, TimeoutDelegate, Timeout, false);
		return true;
	}
	return false;
}

void ATerMinigunWalkerAIController::StopReposition()
{
	if (IsRepositioning()) CancelCombatMovement();
}

void ATerMinigunWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	ATerMinigunWalkerCharacter* Enemy = GetMinigunEnemy();
	if (!IsValid(Enemy)) return;

	if (PatrolRequestID.IsValid() && RequestID == PatrolRequestID)
	{
		PatrolRequestID = FAIRequestID::InvalidRequest;
		Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;
		if (bPatrolling)
		{
			const float Wait = FMath::Max(0.1f, FMath::FRandRange(PatrolWaitMin, FMath::Max(PatrolWaitMin, PatrolWaitMax)));
			GetWorldTimerManager().SetTimer(PatrolWaitTimerHandle, this, &ThisClass::RequestPatrolMove, Wait, false);
		}
		return;
	}

	if (ApproachRequestID.IsValid() && RequestID == ApproachRequestID)
	{
		// 도착했는데도 쏠 수 없으면 CheckFirePosition 이 잠시 뒤 다시 경로를 잡는다.
		ApproachRequestID = FAIRequestID::InvalidRequest;
		Enemy->GetCharacterMovement()->bOrientRotationToMovement = false;
		NextApproachRequestTime = GetWorld()->GetTimeSeconds() + TerMinigunAIPrivate::ApproachRetryDelay;
		return;
	}

	if (RepositionRequestID.IsValid() && RequestID == RepositionRequestID)
	{
		RepositionRequestID = FAIRequestID::InvalidRequest;
		GetWorldTimerManager().ClearTimer(RepositionTimeoutHandle);
		// 도착한 뒤에도 플레이어를 바라본다.
		Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->DefaultWalkSpeed;
	}
}
