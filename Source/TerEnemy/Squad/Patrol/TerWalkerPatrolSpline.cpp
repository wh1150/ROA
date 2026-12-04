#include "TerWalkerPatrolSpline.h"
#include "Components/SplineComponent.h"
#include "Character/TerWalkerCharacter.h"
#include "Controller/TerWalkerAIController.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace TerWalkerPatrolSplinePrivate
{
	// 점에 닿기 전 방향 전환 시점을 놓치지 않을 만큼 자주 본다. 이동 명령은 목표 점이 바뀔 때만 준다.
	constexpr float UpdateInterval = 0.1f;
	constexpr float ArriveRadius = 100.f;
	// 다른 멤버들보다 자기 자리에서 이만큼 더 멀면 뒤처진 것으로 본다.
	constexpr float StragglerDistance = 400.f;
	// 앞 스쿼드와의 간격이 (한 바퀴 / 스쿼드 수) × 이 비율보다 좁으면 점에서 기다린다.
	constexpr double MinSquadGapRatio = 0.5;
	const FVector NavProjectExtent(100.f, 100.f, 500.f);

	int32 PosMod(const int32 Value, const int32 Mod)
	{
		const int32 Result = Value % Mod;
		return Result < 0 ? Result + Mod : Result;
	}

	double PosMod(const double Value, const double Mod)
	{
		const double Result = FMath::Fmod(Value, Mod);
		return Result < 0.0 ? Result + Mod : Result;
	}
}

ATerWalkerPatrolSpline::ATerWalkerPatrolSpline()
{
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
}

void ATerWalkerPatrolSpline::BeginPlay()
{
	using namespace TerWalkerPatrolSplinePrivate;

	const int32 CycleCount = GetCycleCount();
	CumulativeLengths.SetNumZeroed(CycleCount + 1);
	for (int32 Cursor = 1; Cursor <= CycleCount; ++Cursor)
	{
		CumulativeLengths[Cursor] = CumulativeLengths[Cursor - 1] + FVector::Dist2D(GetWaypoint(Cursor - 1), GetWaypoint(Cursor));
	}

	// 스쿼드끼리 한 바퀴를 나눈 간격의 점에서, 첫 스쿼드는 랜덤한 점에서 시작한다.
	SquadStates.SetNum(Squads.Num());
	const int32 BaseCursor = CycleCount > 0 ? FMath::RandRange(0, CycleCount - 1) : 0;
	for (int32 SquadIndex = 0; SquadIndex < SquadStates.Num(); ++SquadIndex)
	{
		const int32 Step = FMath::RoundToInt(static_cast<float>(CycleCount) * SquadIndex / SquadStates.Num());
		SquadStates[SquadIndex].Cursor = CycleCount > 0 ? PosMod(BaseCursor + Step, CycleCount) : 0;
	}

	Super::BeginPlay();
	SquadStates.SetNum(Squads.Num());

	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 SquadIndex = 0; SquadIndex < SquadStates.Num(); ++SquadIndex)
	{
		if (Squads[SquadIndex].Members.IsEmpty()) continue;
		SquadStates[SquadIndex].Phase = EPhase::Gathering;
		SquadStates[SquadIndex].GatherStartTime = Now;
	}

	if (!Squads.IsEmpty() && CycleCount > 0)
	{
		GetWorldTimerManager().SetTimer(UpdateTimerHandle, this, &ThisClass::UpdateSquads, UpdateInterval, true);
	}
}

void ATerWalkerPatrolSpline::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(UpdateTimerHandle);
	Super::EndPlay(EndPlayReason);
}

void ATerWalkerPatrolSpline::OnSquadMembersChanged(const int32 SquadIndex)
{
	if (!SquadStates.IsValidIndex(SquadIndex)) return;
	FSquadState& State = SquadStates[SquadIndex];
	BuildSlotOffsets(State, Squads[SquadIndex].Members.Num());
	if (Squads[SquadIndex].Members.IsEmpty()) State.Phase = EPhase::Empty;
}

void ATerWalkerPatrolSpline::OnSquadSleepChanged(const int32 SquadIndex, const bool bSleeping)
{
	if (bSleeping || !SquadStates.IsValidIndex(SquadIndex)) return;
	FSquadState& State = SquadStates[SquadIndex];
	const double Now = GetWorld()->GetTimeSeconds();
	
	// 자는 동안 지난 시간으로 모이기 제한·뒤처짐·끝점 대기가 바로 끝나지 않게 다시 잰다.
	if (State.Phase == EPhase::Gathering) State.GatherStartTime = Now;
	if (State.EndPointWaitStartTime >= 0.0) State.EndPointWaitStartTime = Now;
	State.StragglerTime = 0.f;
	
	// 멈추며 이동이 끊겼으므로 현재 목표 점을 다시 지시한다.
	for (int32& Issued : State.IssuedCursors) Issued = INDEX_NONE;
}

void ATerWalkerPatrolSpline::UpdateSquads()
{
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		UpdateSquad(SquadIndex);
	}
}

void ATerWalkerPatrolSpline::UpdateSquad(const int32 SquadIndex)
{
	using namespace TerWalkerPatrolSplinePrivate;
	if (!SquadStates.IsValidIndex(SquadIndex)) return;
	const int32 CycleCount = GetCycleCount();
	if (CycleCount <= 0) return;

	// 사라지거나 죽은 멤버 정리
	TArray<TObjectPtr<ATerWalkerCharacter>>& Members = Squads[SquadIndex].Members;
	if (Members.RemoveAll([](const TObjectPtr<ATerWalkerCharacter>& Walker) { return !IsValid(Walker); }) > 0)
	{
		OnSquadMembersChanged(SquadIndex);
	}
	TArray<ATerWalkerCharacter*> DeadMembers;
	for (ATerWalkerCharacter* Member : Members)
	{
		if (!IsMemberAlive(Member)) DeadMembers.Add(Member);
	}
	for (ATerWalkerCharacter* Member : DeadMembers) HandleMemberGone(Member);

	FSquadState& State = SquadStates[SquadIndex];
	if (Members.IsEmpty())
	{
		State.Phase = EPhase::Empty;
		return;
	}
	if (IsSquadSleeping(SquadIndex)) return;
	if (State.SlotOffsets.Num() != Members.Num()) BuildSlotOffsets(State, Members.Num());

	// 전투 중에는 지휘하지 않는다.
	if (GetSquadTarget(SquadIndex))
	{
		State.Phase = EPhase::Combat;
		return;
	}

	// 전투가 끝났거나 빈 스쿼드에 새 멤버가 들어왔으면 가장 가까운 스플라인 점에 모인다.
	const double Now = GetWorld()->GetTimeSeconds();
	if (State.Phase == EPhase::Empty || State.Phase == EPhase::Combat)
	{
		FVector Centroid = FVector::ZeroVector;
		for (const ATerWalkerCharacter* Member : Members) Centroid += Member->GetActorLocation();
		Centroid /= Members.Num();
		State.Cursor = FindNearestCursor(Centroid, State.Cursor);
		State.Phase = EPhase::Gathering;
		State.GatherStartTime = Now;
		State.StragglerTime = 0.f;
		State.EndPointWaitStartTime = -1.0;
		for (int32& Issued : State.IssuedCursors) Issued = INDEX_NONE;
	}

	// 순찰 속도는 늘 일정하다. 모두 가장 느린 멤버의 걸음으로 걷는다.
	float Speed = TNumericLimits<float>::Max();
	for (const ATerWalkerCharacter* Member : Members) Speed = FMath::Min(Speed, Member->IdleWalkSpeed);

	// 멤버들이 자기 자리(목표 점 + 오프셋)까지 남은 거리
	double DistanceSum = 0.0;
	int32 ReadyCount = 0;
	double MinDistance = TNumericLimits<double>::Max();
	double MaxDistance = 0.0;
	bool bMemberNotReady = false;
	for (int32 MemberIndex = 0; MemberIndex < Members.Num(); ++MemberIndex)
	{
		const ATerWalkerCharacter* Member = Members[MemberIndex];
		const ATerWalkerAIController* Controller = Cast<ATerWalkerAIController>(Member->GetController());
		if (!Controller || !Controller->IsIdleMovementActive())
		{
			bMemberNotReady = true;
			continue;
		}
		const double Distance = FVector::Dist2D(Member->GetActorLocation(), GetSlotLocation(State.Cursor, State.SlotOffsets[MemberIndex]));
		DistanceSum += Distance;
		MinDistance = FMath::Min(MinDistance, Distance);
		MaxDistance = FMath::Max(MaxDistance, Distance);
		++ReadyCount;
	}

	if (State.Phase == EPhase::Gathering)
	{
		const bool bAllArrived = !bMemberNotReady && ReadyCount > 0 && MaxDistance <= ArriveRadius;
		if (bAllArrived || Now - State.GatherStartTime >= GatherTimeout)
		{
			State.Phase = EPhase::Patrolling;
			State.StragglerTime = 0.f;
			State.Cursor = PosMod(State.Cursor + 1, CycleCount);
		}
		IssueMoves(State, Members, Speed, State.Phase == EPhase::Gathering || ShouldWaitAtPoint(State.Cursor));
		return;
	}

	// 순찰: 스쿼드가 점에 가까워지면 다음 점으로 방향을 튼다. 뒤처진 멤버나 앞 스쿼드가 있으면 이 점에서 기다린다.
	// 끝점 대기를 하는 점은 미리 틀지 않고 도착해 멈춘 뒤 EndPointWaitTime 이 지나야 돌아간다.
	const bool bWaitAtPoint = ShouldWaitAtPoint(State.Cursor);
	const double TurnDistance = bWaitAtPoint ? ArriveRadius : FMath::Max(static_cast<double>(ArriveRadius), Speed * TurnLeadTime);
	if (ReadyCount > 0 && DistanceSum / ReadyCount <= TurnDistance)
	{
		const bool bStraggler = bMemberNotReady || MaxDistance > MinDistance + StragglerDistance;
		State.StragglerTime = bStraggler ? State.StragglerTime + UpdateInterval : 0.f;
		const bool bWaitStraggler = bStraggler && State.StragglerTime < StragglerWaitTime;
		if (bWaitAtPoint && State.EndPointWaitStartTime < 0.0) State.EndPointWaitStartTime = Now;
		const bool bWaitEndPoint = bWaitAtPoint && Now - State.EndPointWaitStartTime < EndPointWaitTime;
		if (!bWaitStraggler && !bWaitEndPoint && !IsBlockedBySquadAhead(SquadIndex))
		{
			State.Cursor = PosMod(State.Cursor + 1, CycleCount);
			State.StragglerTime = 0.f;
			State.EndPointWaitStartTime = -1.0;
		}
	}
	IssueMoves(State, Members, Speed, ShouldWaitAtPoint(State.Cursor));
}

bool ATerWalkerPatrolSpline::ShouldWaitAtPoint(const int32 Cursor) const
{
	if (EndPointWaitTime <= 0.f || Spline->IsClosedLoop()) return false;
	const int32 PointIndex = GetPointIndex(Cursor);
	return PointIndex == 0 || PointIndex == Spline->GetNumberOfSplinePoints() - 1;
}

// 목표 점이 바뀐 멤버, 또는 이동이 끝났는데 아직 자리에 못 간 멤버에게만 이동 명령을 준다.
void ATerWalkerPatrolSpline::IssueMoves(FSquadState& State, const TArray<TObjectPtr<ATerWalkerCharacter>>& Members, const float Speed, const bool bStopOnFinish)
{
	using namespace TerWalkerPatrolSplinePrivate;
	for (int32 MemberIndex = 0; MemberIndex < Members.Num(); ++MemberIndex)
	{
		ATerWalkerCharacter* Member = Members[MemberIndex];
		ATerWalkerAIController* Controller = Cast<ATerWalkerAIController>(Member->GetController());
		if (!Controller || !Controller->IsIdleMovementActive())
		{
			State.IssuedCursors[MemberIndex] = INDEX_NONE;
			continue;
		}

		const FVector Slot = GetSlotLocation(State.Cursor, State.SlotOffsets[MemberIndex]);
		const bool bCursorChanged = State.IssuedCursors[MemberIndex] != State.Cursor;
		const bool bNeedsRetry = !Controller->HasIdleMoveRequest()
			&& FVector::DistSquared2D(Member->GetActorLocation(), Slot) > FMath::Square(ArriveRadius);
		if (!bCursorChanged && !bNeedsRetry) continue;

		if (Controller->RequestIdleMoveTo(Slot, Speed, bStopOnFinish))
		{
			State.IssuedCursors[MemberIndex] = State.Cursor;
		}
	}
}

bool ATerWalkerPatrolSpline::IsBlockedBySquadAhead(const int32 SquadIndex) const
{
	if (SquadStates.Num() <= 1 || CumulativeLengths.IsEmpty()) return false;

	const double Cycle = FMath::Max(1.0, CumulativeLengths.Last());
	const double MinGap = Cycle / SquadStates.Num() * TerWalkerPatrolSplinePrivate::MinSquadGapRatio;
	const double Progress = GetSquadProgress(SquadIndex);
	for (int32 Other = 0; Other < SquadStates.Num(); ++Other)
	{
		const EPhase OtherPhase = SquadStates[Other].Phase;
		if (Other == SquadIndex || Squads[Other].bSleeping || (OtherPhase != EPhase::Gathering && OtherPhase != EPhase::Patrolling)) continue;

		const double Gap = TerWalkerPatrolSplinePrivate::PosMod(GetSquadProgress(Other) - Progress, Cycle);
		// 같은 자리면 번호가 앞선 스쿼드를 앞으로 본다(서로 막지 않게).
		if (Gap == 0.0 && Other > SquadIndex) continue;
		if (Gap < MinGap) return true;
	}
	return false;
}

double ATerWalkerPatrolSpline::GetSquadProgress(const int32 SquadIndex) const
{
	const int32 CycleCount = GetCycleCount();
	const FSquadState& State = SquadStates[SquadIndex];
	const TArray<TObjectPtr<ATerWalkerCharacter>>& Members = Squads[SquadIndex].Members;
	if (CycleCount <= 0 || CumulativeLengths.Num() != CycleCount + 1) return 0.0;

	// 목표 점까지 누적 거리에서 스쿼드 중심이 남긴 거리를 뺀다.
	const int32 TargetCursor = State.Cursor == 0 ? CycleCount : State.Cursor;
	const double TargetProgress = CumulativeLengths[TargetCursor];
	if (Members.IsEmpty() || State.Phase != EPhase::Patrolling) return TargetProgress;

	FVector Anchor = FVector::ZeroVector;
	int32 Count = 0;
	for (int32 MemberIndex = 0; MemberIndex < Members.Num() && MemberIndex < State.SlotOffsets.Num(); ++MemberIndex)
	{
		if (!IsValid(Members[MemberIndex])) continue;
		Anchor += Members[MemberIndex]->GetActorLocation() - State.SlotOffsets[MemberIndex];
		++Count;
	}
	if (Count == 0) return TargetProgress;
	Anchor /= Count;

	const double SegmentLength = TargetProgress - CumulativeLengths[TargetCursor - 1];
	return TargetProgress - FMath::Clamp(FVector::Dist2D(Anchor, GetWaypoint(State.Cursor)), 0.0, SegmentLength);
}

int32 ATerWalkerPatrolSpline::GetCycleCount() const
{
	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	if (PointCount < 2) return PointCount;
	return Spline->IsClosedLoop() ? PointCount : PointCount * 2 - 2;
}

int32 ATerWalkerPatrolSpline::GetPointIndex(const int32 Cursor) const
{
	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	const int32 CycleCount = GetCycleCount();
	if (CycleCount <= 0) return 0;

	const int32 Step = TerWalkerPatrolSplinePrivate::PosMod(Cursor, CycleCount);
	// 열린 스플라인 왕복: 0 → 끝까지 간 뒤 1 까지 되돌아온다.
	const int32 Index = Spline->IsClosedLoop() || Step < PointCount ? Step : PointCount * 2 - 2 - Step;
	return bReverseDirection ? PointCount - 1 - Index : Index;
}

FVector ATerWalkerPatrolSpline::GetWaypoint(const int32 Cursor) const
{
	return Spline->GetLocationAtSplinePoint(GetPointIndex(Cursor), ESplineCoordinateSpace::World);
}

FVector ATerWalkerPatrolSpline::GetSlotLocation(const int32 Cursor, const FVector& Offset) const
{
	const FVector Base = GetWaypoint(Cursor);
	if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Projected;
		if (Navigation->ProjectPointToNavigation(Base + Offset, Projected, TerWalkerPatrolSplinePrivate::NavProjectExtent)) return Projected.Location;
		if (Navigation->ProjectPointToNavigation(Base, Projected, TerWalkerPatrolSplinePrivate::NavProjectExtent)) return Projected.Location;
	}
	return Base + Offset;
}

int32 ATerWalkerPatrolSpline::FindNearestCursor(const FVector& Location, const int32 PreviousCursor) const
{
	const int32 CycleCount = GetCycleCount();
	int32 BestCursor = 0;
	double BestDistance = TNumericLimits<double>::Max();
	int32 BestOrder = TNumericLimits<int32>::Max();
	for (int32 Cursor = 0; Cursor < CycleCount; ++Cursor)
	{
		const double Distance = FVector::DistSquared2D(Location, GetWaypoint(Cursor));
		// 같은 점(열린 스플라인의 갈 때/올 때)이면 PreviousCursor 다음에 먼저 오는 쪽
		const int32 Order = TerWalkerPatrolSplinePrivate::PosMod(Cursor - PreviousCursor, CycleCount);
		if (Distance < BestDistance - 1.0 || (FMath::Abs(Distance - BestDistance) <= 1.0 && Order < BestOrder))
		{
			BestDistance = Distance;
			BestOrder = Order;
			BestCursor = Cursor;
		}
	}
	return BestCursor;
}

// 원 안에 멤버 자리를 MemberSpacing 이상 떨어지게 뿌린다. 인원이 많으면 원을 넓힌다.
void ATerWalkerPatrolSpline::BuildSlotOffsets(FSquadState& State, const int32 Count) const
{
	State.SlotOffsets.Reset(Count);
	State.IssuedCursors.Init(INDEX_NONE, Count);
	if (Count <= 0) return;

	const float Radius = FMath::Max(ClusterRadius, MemberSpacing * 0.75f * FMath::Sqrt(static_cast<float>(Count)));
	for (int32 SlotIndex = 0; SlotIndex < Count; ++SlotIndex)
	{
		FVector Best = FVector::ZeroVector;
		float BestMinDistance = -1.f;
		for (int32 Try = 0; Try < 40; ++Try)
		{
			const FVector2D Point = FMath::RandPointInCircle(Radius);
			const FVector Candidate(Point.X, Point.Y, 0.f);
			float MinDistance = TNumericLimits<float>::Max();
			for (const FVector& Placed : State.SlotOffsets)
			{
				MinDistance = FMath::Min(MinDistance, static_cast<float>(FVector::Dist2D(Placed, Candidate)));
			}
			if (MinDistance > BestMinDistance)
			{
				BestMinDistance = MinDistance;
				Best = Candidate;
			}
			if (MinDistance >= MemberSpacing) break;
		}
		State.SlotOffsets.Add(Best);
	}
}
