// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetPingComponent.generated.h"

class UPrimitiveComponent;
struct FHitResult;

UENUM(BlueprintType)
enum class ETerSugetPingRouteStatus : uint8
{
	None,
	Pending,
	Ready,
	Failed,
};

/** 수젯의 핑 목적지와 프레임별 이동 경로를 관리한다. */
UCLASS()
class TERGAME_API UTerSugetPingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	bool HasPingDestination() const { return bHasPingDestination; }
	FVector GetPingLocation() const { return PingLocation; }
	FVector GetMoveGoal() const { return PingMoveGoal; }
	ETerSugetPingRouteStatus GetPingRouteStatus() const { return PingRouteStatus; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class ATerSuget;
	friend struct FTerSugetStateTreeTestAccess;

	bool MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination);
	bool ClearDestination();
	void UpdatePingMovement(float DeltaSeconds, float MoveSpeed);

	bool IsPingSegmentClear(const FVector& Start, const FVector& End, FHitResult& Hit) const;

	// --- 경로 탐색 자료형 -----------------------------
	// Work units are resumable node comparisons/graph steps, not a hard wall-clock guarantee.
	struct FPingRouteBudget
	{
		int32 Queries = 64;
		int32 Operations = 2048;
		double Deadline = 0.0;
		bool HasWork() const;
	};
	enum class EPingRoutePhase : uint8 { None, Direct, AddNodes, Expand, Select, Relax, Reconstruct, Validate, Commit, Done, Failed };
	struct FPingRouteSearch
	{
		EPingRoutePhase Phase = EPingRoutePhase::None;
		FVector Start = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		float Radius = 0.0f;
		FName Profile;
		TWeakObjectPtr<AActor> Leader;
		TArray<FVector> Nodes;
		TArray<FVector> Candidates;
		TArray<FVector> BestRoute;
		TMap<uint64, float> Edges;
		TSet<TWeakObjectPtr<UPrimitiveComponent>> Expanded;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Blockers;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> NextBlockers;
		TArray<float> Distances;
		TArray<int32> Previous;
		TArray<bool> Visited;
		float BestDistance = BIG_NUMBER;
		int32 Pass = 0;
		int32 PreviousNodeCount = 2;
		int32 BlockerIndex = 0;
		int32 CandidateIndex = 0;
		int32 CompareIndex = 0;
		int32 SelectIndex = 0;
		int32 Nearest = INDEX_NONE;
		int32 RelaxIndex = 0;
		int32 RouteIndex = 0;
		bool IsActive() const;
		void Reset();
	};

	void BeginPingRouteSearch(const FVector& Goal, const FHitResult* DirectHit = nullptr);
	void AdvancePingRouteSearch(FPingRouteBudget& Budget);
	void CancelPingRouteSearch();

	// --- 핑 이동 및 경로 탐색 -----------------------------
	bool bHasPingDestination = false;
	FVector PingLocation = FVector::ZeroVector;
	FVector PingMoveGoal = FVector::ZeroVector;
	TArray<FVector> PingWaypoints;
	int32 PingWaypointIndex = 0;
	double NextPingRouteCheckAt = 0.0;
	FPingRouteSearch PingRouteSearch;
	ETerSugetPingRouteStatus PingRouteStatus = ETerSugetPingRouteStatus::None;
	int32 PingShortcutIndex = INDEX_NONE;
};
