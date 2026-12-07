#pragma once

#include "CoreMinimal.h"
#include "TerWalkerPatrolZone.h"
#include "TerWalkerPatrolSpline.generated.h"

class USplineComponent;

/**
 * 스플라인 점을 차례로 도는 순찰 스쿼드들. 곡선은 따라가지 않고 점에서 점으로 곧게 걷는다.
 * 시작하면 각 스쿼드가 서로 떨어진 스플라인 점에 모이고, 다 모이면 원 안에서 서로 간격을 둔 채 같은 속도로 점을 따라 걷는다.
 * 닫힌 스플라인은 한 방향으로 돌고, 열린 스플라인은 왕복한다. 전투가 끝나면 살아남은 멤버가 가장 가까운 스플라인 점에 다시 모여 순찰한다.
 */
UCLASS()
class TERENEMY_API ATerWalkerPatrolSpline : public ATerWalkerPatrolZone
{
	GENERATED_BODY()

public:
	ATerWalkerPatrolSpline();

	virtual bool DrivesMemberMovement() const override { return true; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnSquadMembersChanged(int32 SquadIndex) override;
	virtual void OnSquadSleepChanged(int32 SquadIndex, bool bSleeping) override;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Patrol")
	TObjectPtr<USplineComponent> Spline;

	// 켜면 마지막 점 → 첫 점 방향으로 순찰한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol")
	bool bReverseDirection = false;

	// 스쿼드가 뭉쳐 걷는 원의 반경. 인원이 많아 간격을 못 지키면 그만큼 넓어진다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="cm", ClampMin="0.0"))
	float ClusterRadius = 300.f;

	// 멤버 사이 최소 간격
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="cm", ClampMin="100.0"))
	float MemberSpacing = 150.f;

	// 점에 이 시간만큼 남았을 때 다음 점으로 방향을 틀기 시작한다. 클수록 모서리를 크게 돈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="s", ClampMin="0.0"))
	float TurnLeadTime = 0.5f;

	// 열린 스플라인의 양 끝점(되돌아가는 점)에 도착하면 이 시간만큼 서 있다가 돌아간다. 0 이면 바로 돌아간다. 닫힌 스플라인에는 쓰이지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="s", ClampMin="0.0"))
	float EndPointWaitTime = 3.f;

	// 모일 때 이 시간이 지나면 다 모이지 않아도 순찰을 시작한다(못 오는 멤버는 뒤따라온다).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="s", ClampMin="0.0"))
	float GatherTimeout = 20.f;

	// 뒤처진 멤버를 점에서 기다리는 최대 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol", meta=(Units="s", ClampMin="0.0"))
	float StragglerWaitTime = 5.f;

private:
	enum class EPhase : uint8 { Empty, Combat, Gathering, Patrolling };

	struct FSquadState
	{
		EPhase Phase = EPhase::Empty;
		// 순찰 순서상 지금 향하는 점. 닫힌 스플라인은 점 개수, 열린 스플라인은 왕복 순서(0 → 끝 → 1)만큼 되풀이된다.
		int32 Cursor = 0;
		double GatherStartTime = 0.0;
		float StragglerTime = 0.f;
		// 끝점에서 대기를 시작한 시각. 대기 중이 아니면 음수.
		double EndPointWaitStartTime = -1.0;
		// 멤버 순서별 원 안 자리(월드 방향 고정). 모두 같은 길을 평행 이동해 걸으므로 대형이 유지되고 서로 엇갈리지 않는다.
		TArray<FVector> SlotOffsets;
		// 멤버 순서별로 마지막에 이동 명령을 준 Cursor
		TArray<int32> IssuedCursors;
	};

	void UpdateSquads();
	void UpdateSquad(int32 SquadIndex);
	bool IsBlockedBySquadAhead(int32 SquadIndex) const;
	void IssueMoves(FSquadState& State, const TArray<TObjectPtr<ATerWalkerCharacter>>& Members, float Speed, bool bStopOnFinish);

	int32 GetCycleCount() const;
	int32 GetPointIndex(int32 Cursor) const;
	// 끝점 대기를 해야 하는 점인가(열린 스플라인의 첫 점·마지막 점, 대기 시간이 있을 때)
	bool ShouldWaitAtPoint(int32 Cursor) const;
	FVector GetWaypoint(int32 Cursor) const;
	FVector GetSlotLocation(int32 Cursor, const FVector& Offset) const;
	// 스쿼드가 순찰 한 바퀴 중 어디쯤인지(cm). 스쿼드 간격 판단용.
	double GetSquadProgress(int32 SquadIndex) const;
	// Location 에서 가장 가까운 점의 Cursor. 열린 스플라인은 같은 점이 두 번 나오므로 PreviousCursor 다음에 오는 쪽을 고른다.
	int32 FindNearestCursor(const FVector& Location, int32 PreviousCursor) const;
	void BuildSlotOffsets(FSquadState& State, int32 Count) const;

	TArray<FSquadState> SquadStates;
	// Cursor 별 누적 거리. [Cursor] 는 Cursor 0 에서 그 점까지, [CycleCount] 는 한 바퀴 길이.
	TArray<double> CumulativeLengths;
	FTimerHandle UpdateTimerHandle;
};
