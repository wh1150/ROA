#include "Common/TerDroneStandaloneComponent.h"

#include "AbilitySystemComponent.h"
#include "Character/TerStrafeDrone.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerDroneGroup.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

namespace TerDroneStandalonePrivate
{
	constexpr float PerceptionInterval = 0.25f;
}

UTerDroneStandaloneComponent::UTerDroneStandaloneComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

ATerStrafeDrone* UTerDroneStandaloneComponent::GetDrone() const
{
	return Cast<ATerStrafeDrone>(GetOwner());
}

void UTerDroneStandaloneComponent::StartStandalone()
{
	ATerStrafeDrone* Drone = GetDrone();
	if (!Drone) return;
	bStarted = true;
	Home = Drone->GetActorLocation();
	PatrolCarrot = Home;
	PatrolGoal = Home;
	PatrolWaitUntil = GetWorld()->GetTimeSeconds() + FMath::FRandRange(PatrolWaitTime.X, FMath::Max(PatrolWaitTime.X, PatrolWaitTime.Y));
	// 드론마다 감지 시각을 흩어 같은 프레임에 몰리지 않게 한다.
	NextPerceptionTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.0f, TerDroneStandalonePrivate::PerceptionInterval);
	Target.Reset();
	SetComponentTickEnabled(true);
}

void UTerDroneStandaloneComponent::JoinGroup(ATerDroneGroup* InGroup)
{
	ATerStrafeDrone* Drone = GetDrone();
	if (!InGroup || !Drone) return;
	if (!bStarted) StartStandalone();
	Group = InGroup;
	// 무리의 구역을 함께 순찰한다.
	Home = InGroup->GetPatrolCenter();
	PatrolRadius = InGroup->PatrolRadius;
	PatrolHeightRange = InGroup->PatrolHeightRange;
	PatrolCarrot = Drone->GetActorLocation();
	PickPatrolPoint();
}

void UTerDroneStandaloneComponent::Alert(AActor* NewTarget)
{
	ATerStrafeDrone* Drone = GetDrone();
	if (Drone && NewTarget && !Target.IsValid()) Engage(*Drone, NewTarget);
}

void UTerDroneStandaloneComponent::StandDown()
{
	ATerStrafeDrone* Drone = GetDrone();
	if (Drone && Target.IsValid()) Disengage(*Drone);
}

void UTerDroneStandaloneComponent::ReleaseGroupAttack(const ATerStrafeDrone& Drone) const
{
	if (ATerDroneGroup* GroupActor = Group.Get()) GroupActor->ReleaseAttack(&Drone);
}

void UTerDroneStandaloneComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ATerStrafeDrone* Drone = GetDrone();
	if (!bStarted || !Drone) return;
	// 추락·탑승·폭발로 쓰러진 드론은 더 지휘하지 않는다. 잔해까지 사라지면(풀 반환 상태) 액터를 지운다.
	if (Drone->IsInactive())
	{
		SetComponentTickEnabled(false);
		Drone->Destroy();
		return;
	}
	if (!Drone->IsAlive()) return;

	const UAbilitySystemComponent* AbilitySystem = Drone->GetAbilitySystemComponent();
	if (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

	UpdatePerception(*Drone);
	if (AActor* TargetActor = Target.Get()) TickCombat(*Drone, *TargetActor);
	else TickPatrol(*Drone, DeltaTime);
}

bool UTerDroneStandaloneComponent::CanSee(const ATerStrafeDrone& Drone, const AActor& Candidate, const bool bRequireCone) const
{
	const FVector Eye = Drone.GetAttackOrigin();
	const FVector Point = Candidate.GetActorLocation();
	const FVector ToTarget = Point - Eye;
	const float Range = bRequireCone ? SightRadius : LoseSightRadius;
	if (ToTarget.SizeSquared() > FMath::Square(Range)) return false;
	if (bRequireCone)
	{
		const FVector Forward = Drone.GetActorForwardVector().GetSafeNormal2D();
		const FVector Flat = ToTarget.GetSafeNormal2D();
		if (!Forward.IsNearlyZero() && !Flat.IsNearlyZero()
			&& FVector::DotProduct(Forward, Flat) < FMath::Cos(FMath::DegreesToRadians(SightHalfAngle))) return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneStandaloneSight), false, &Drone);
	Params.AddIgnoredActor(&Candidate);
	FHitResult Blocker;
	return !GetWorld()->LineTraceSingleByChannel(Blocker, Eye, Point, ECC_Visibility, Params);
}

void UTerDroneStandaloneComponent::UpdatePerception(ATerStrafeDrone& Drone)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextPerceptionTime) return;
	NextPerceptionTime = Now + TerDroneStandalonePrivate::PerceptionInterval;

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	ATerDroneGroup* GroupActor = Group.Get();
	if (AActor* TargetActor = Target.Get())
	{
		if (CanSee(Drone, *TargetActor, false))
		{
			LastSeenTime = Now;
			// 무리는 누구 하나라도 보고 있는 동안 대상을 놓치지 않는다.
			if (GroupActor) GroupActor->ReportSighting(TargetActor);
		}
		else if (!GroupActor && Now - LastSeenTime >= LoseSightTime) Disengage(Drone);
		return;
	}
	if (!Player || !CanSee(Drone, *Player, true)) return;
	// 무리에 속했으면 무리 전체가 함께 전투에 들어간다(이 드론도 Alert로 들어온다).
	if (GroupActor) GroupActor->ReportSighting(Player);
	else Engage(Drone, Player);
}

void UTerDroneStandaloneComponent::Engage(ATerStrafeDrone& Drone, AActor* NewTarget)
{
	Target = NewTarget;
	LastSeenTime = GetWorld()->GetTimeSeconds();
	Attack = EAttack::WaitStrafe;
	NextAttackTime = LastSeenTime + InitialAttackDelay;
	Drone.SetFocusTarget(NewTarget);
}

void UTerDroneStandaloneComponent::Disengage(ATerStrafeDrone& Drone)
{
	Target.Reset();
	Drone.SetFocusTarget(nullptr);
	// 놓친 자리에서 순찰 구역 쪽으로 천천히 돌아간다.
	PatrolCarrot = Drone.GetActorLocation();
	PickPatrolPoint();
}

void UTerDroneStandaloneComponent::PickPatrolPoint()
{
	const FVector2D Offset = FMath::RandPointInCircle(PatrolRadius);
	PatrolGoal = Home + FVector(Offset.X, Offset.Y, FMath::FRandRange(-PatrolHeightRange, PatrolHeightRange));
	PatrolWaitUntil = 0.0f;
}

void UTerDroneStandaloneComponent::TickPatrol(ATerStrafeDrone& Drone, const float DeltaTime)
{
	// 공격 중에 놓쳤다면 그 공격 동작은 마저 끝낸다(경로 비행·조준은 드론이 스스로 마무리한다).
	if (!Drone.IsAvailableForStrafe()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	// 목표 지점을 일정 속도로 끌고 가 드론이 그 뒤를 부드럽게 따라 날게 한다(바로 먼 지점을 주면 최고 속도로 돌진한다).
	const FVector Previous = PatrolCarrot;
	if (PatrolWaitUntil <= 0.0f)
	{
		const FVector ToGoal = PatrolGoal - PatrolCarrot;
		const double Step = PatrolSpeed * DeltaTime;
		PatrolCarrot = ToGoal.Size() <= Step ? PatrolGoal : PatrolCarrot + ToGoal.GetSafeNormal() * Step;
		if (PatrolCarrot.Equals(PatrolGoal, 1.0) && FVector::DistSquared(Drone.GetActorLocation(), PatrolGoal) < FMath::Square(150.0))
		{
			PatrolWaitUntil = Now + FMath::FRandRange(PatrolWaitTime.X, FMath::Max(PatrolWaitTime.X, PatrolWaitTime.Y));
		}
	}
	else if (Now >= PatrolWaitUntil)
	{
		PickPatrolPoint();
	}
	Drone.SetHoldPoint(PatrolCarrot, DeltaTime > 0.0f ? (PatrolCarrot - Previous) / DeltaTime : FVector::ZeroVector);
}

void UTerDroneStandaloneComponent::TickCombat(ATerStrafeDrone& Drone, AActor& TargetActor)
{
	// 분대 대형처럼 대상 주위의 구면 위에 자리를 잡는다. 혼자면 지금 있는 쪽, 무리면 무리가 나눠 준 방향이다.
	const FVector TargetLocation = TargetActor.GetActorLocation();
	ATerDroneGroup* GroupActor = Group.Get();
	FVector Away = GroupActor ? GroupActor->GetSlotDirection(&Drone) : (Drone.GetActorLocation() - TargetLocation).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = -TargetActor.GetActorForwardVector().GetSafeNormal2D();
	const double Elevation = FMath::DegreesToRadians(EngageElevation);
	const FVector Slot = TargetLocation + (Away * FMath::Cos(Elevation) + FVector::UpVector * FMath::Sin(Elevation)) * EngageDistance;
	Drone.SetHoldPoint(Slot, TargetActor.GetVelocity());
	PatrolCarrot = Drone.GetActorLocation();

	// 기총소사 → (대기 비행 복귀) → 조준사격 → 다시 기총소사를 번갈아 쓴다.
	// 무리에 속했으면 공격을 시작할 때마다 무리에게 순번을 받고, 끝나면 돌려준다(한꺼번에 몰리지 않게).
	const float Now = GetWorld()->GetTimeSeconds();
	auto Acquire = [GroupActor, &Drone]() { return !GroupActor || GroupActor->TryAcquireAttack(&Drone); };
	switch (Attack)
	{
	case EAttack::Strafing:
		if (Drone.IsAvailableForStrafe())
		{
			ReleaseGroupAttack(Drone);
			Attack = EAttack::WaitAimed;
			NextAttackTime = Now + StrafeToAimedDelay;
		}
		return;
	case EAttack::Aimed:
		if (!Drone.IsAimedAttacking())
		{
			ReleaseGroupAttack(Drone);
			Attack = EAttack::WaitStrafe;
			NextAttackTime = Now + AimedToStrafeDelay;
		}
		return;
	case EAttack::WaitStrafe:
		if (Now < NextAttackTime || !Acquire()) return;
		if (Drone.BeginStrafe(&TargetActor)) Attack = EAttack::Strafing;
		else ReleaseGroupAttack(Drone);
		return;
	case EAttack::WaitAimed:
		if (Now < NextAttackTime || !Acquire()) return;
		if (Drone.BeginAimedAttack(&TargetActor)) Attack = EAttack::Aimed;
		else ReleaseGroupAttack(Drone);
		return;
	}
}
