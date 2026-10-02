#include "Boss/BossAIController.h"

#include "Boss/BossBaseCharacter.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "Boss/Data/BossBalanceData.h"
#include "Components/StateTreeAIComponent.h"

ABossAIController::ABossAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	StateTreeComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeComponent"));
	StateTreeComponent->SetStartLogicAutomatically(false);
	StateTreeComponent->AddTickPrerequisiteActor(this);
	BrainComponent = StateTreeComponent;
	bStartAILogicOnPossess = false;
}

void ABossAIController::StartCombat(AActor* InTarget)
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!HasAuthority() || !Boss || Boss->IsDead() || !IsValid(InTarget) || InTarget == Boss)
	{
		return;
	}
	// 전투 시작 전에는 StateTree를 실행하지 않는다. 타겟은 아레나에서 명시적으로 전달한다.
	if (const FBossBalanceTableRow* Balance = Boss->GetBalanceValues())
	{
		const FBossBalanceTableRow& Values = *Balance;
		ApproachDistance = Values.ApproachDistance;
		AttackTurnSpeed = Values.AttackTurnSpeed;
		AttackFacingTolerance = Values.AttackFacingTolerance;
		RepositionDistance = Values.RepositionDistance;
		RepositionAngle = Values.RepositionAngle;
		TurnToTargetSpeed = Values.TurnToTargetSpeed;
	}
	EndCombat();
	TargetActor = InTarget;
	bCombatActive = true;
	UpdateCombatContext();
	StateTreeComponent->StartLogic();
}

void ABossAIController::EndCombat()
{
	bCombatActive = false;
	StateTreeComponent->StopLogic(TEXT("Boss combat ended"));
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	TargetActor = nullptr;
	DistanceToTarget = 0.0f;
	AngleToTarget = 0.0f;
	DesiredAction = GetDesiredAction();
}

void ABossAIController::OnUnPossess()
{
	EndCombat();
	Super::OnUnPossess();
}

void ABossAIController::UpdateCombatContext()
{
	DesiredAction = GetDesiredAction();
	const APawn* Boss = GetPawn();
	if (!Boss || !IsValid(TargetActor))
	{
		return;
	}
	const FVector Offset = TargetActor->GetActorLocation() - Boss->GetActorLocation();
	DistanceToTarget = Offset.Size2D();
	AngleToTarget = FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw);
	DesiredAction = GetDesiredAction();
}

void ABossAIController::Tick(float DeltaSeconds)
{
	// StateTree 컴포넌트가 현재 거리/각도를 읽기 전에 갱신한다.
	UpdateCombatContext();
	Super::Tick(DeltaSeconds);
	if (bCombatActive && (!IsValid(TargetActor) || !GetPawn()))
	{
		EndCombat();
		return;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (Boss && IsValid(TargetActor) && !Boss->IsDead() && !Boss->IsStaggered() && Boss->IsTrackingAttackTarget())
	{
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw,
			(TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw, AttackTurnSpeed * DeltaSeconds);
		Boss->SetActorRotation(Rotation);
	}
}

EBossAction ABossAIController::GetDesiredAction() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || Boss->IsDead())
	{
		return EBossAction::Dead;
	}
	if (Boss->IsStaggered())
	{
		return EBossAction::Stagger;
	}
	if (!IsValid(TargetActor))
	{
		return EBossAction::Inactive;
	}
	// 후딜 종료 후 가까운 후방 타겟에는 거리 벌리기를 먼저 선택한다.
	if (DistanceToTarget <= RepositionDistance && FMath::Abs(AngleToTarget) >= RepositionAngle
		&& Boss->PatternSelector->HasAvailablePattern(DistanceToTarget, EBossPatternPurpose::Reposition))
	{
		return EBossAction::Reposition;
	}
	// 해당 거리에서 사용 가능한 공격이 있으면 접근보다 우선한다. 후보 검사는 랜덤 선택을 하지 않는다.
	if (!Boss->PatternSelector->HasAvailablePattern(DistanceToTarget, EBossPatternPurpose::Attack))
	{
		return DistanceToTarget > ApproachDistance ? EBossAction::Approach : EBossAction::Inactive;
	}
	return FMath::Abs(AngleToTarget) > AttackFacingTolerance ? EBossAction::TurnToTarget : EBossAction::Attack;
}

void ABossAIController::TurnTowardsTarget(float DeltaSeconds)
{
	APawn* Boss = GetPawn();
	if (!Boss || !IsValid(TargetActor) || GetDesiredAction() != EBossAction::TurnToTarget)
	{
		return;
	}
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw,
		(TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw, TurnToTargetSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);
	UpdateCombatContext();
}
