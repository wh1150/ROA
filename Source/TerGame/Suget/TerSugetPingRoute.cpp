#include "Suget/TerSugetPingComponent.h"
#include "Suget/TerSuget.h"

#include "Algo/Reverse.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

bool UTerSugetPingComponent::FPingRouteBudget::HasWork() const
{
	return Operations > 0 && FPlatformTime::Seconds() < Deadline;
}

bool UTerSugetPingComponent::FPingRouteSearch::IsActive() const
{
	return Phase != EPingRoutePhase::None && Phase != EPingRoutePhase::Done && Phase != EPingRoutePhase::Failed;
}

void UTerSugetPingComponent::FPingRouteSearch::Reset()
{
	Phase = EPingRoutePhase::None;
	Leader.Reset();
	Nodes.Reset();
	Candidates.Reset();
	BestRoute.Reset();
	Edges.Reset();
	Expanded.Reset();
	Blockers.Reset();
	NextBlockers.Reset();
	Distances.Reset();
	Previous.Reset();
	Visited.Reset();
	BestDistance = BIG_NUMBER;
	Pass = BlockerIndex = CandidateIndex = CompareIndex = SelectIndex = RelaxIndex = RouteIndex = 0;
	PreviousNodeCount = 2;
	Nearest = INDEX_NONE;
}

void UTerSugetPingComponent::CancelPingRouteSearch()
{
	PingRouteSearch.Reset();
	PingShortcutIndex = INDEX_NONE;
}

void UTerSugetPingComponent::BeginPingRouteSearch(const FVector& Goal, const FHitResult* DirectHit)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	CancelPingRouteSearch();
	FPingRouteSearch& Search = PingRouteSearch;
	Search.Start = Suget.GetActorLocation();
	Search.Goal = Goal;
	Search.Radius = Suget.GetCollisionComponent()->GetScaledSphereRadius();
	Search.Profile = Suget.GetCollisionComponent()->GetCollisionProfileName();
	Search.Leader = Suget.GetCompanionLeader();
	Search.Nodes.Add(Search.Start);
	Search.Nodes.Add(Goal);
	// Reuse old route points as candidates, but recheck their occupancy and all edges in this search.
	constexpr int32 MaximumReusedWaypoints = 32; // Leave most of the 128-node graph for new detours.
	for (int32 Index = PingWaypointIndex; Index < PingWaypoints.Num() && Search.Candidates.Num() < MaximumReusedWaypoints; ++Index)
	{
		Search.Candidates.Add(PingWaypoints[Index]);
	}
	if (DirectHit)
	{
		Search.Blockers.Add(DirectHit->GetComponent());
		Search.Edges.Add(uint64(1), BIG_NUMBER);
		Search.Phase = EPingRoutePhase::AddNodes;
	}
	else Search.Phase = EPingRoutePhase::Direct;
	PingRouteStatus = ETerSugetPingRouteStatus::Pending;
}

void UTerSugetPingComponent::AdvancePingRouteSearch(FPingRouteBudget& Budget)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	TRACE_CPUPROFILER_EVENT_SCOPE(SugetPingRouteSlice);
	FPingRouteSearch& Search = PingRouteSearch;
	if (!Search.IsActive()) return;
	if (!GetWorld() || !Search.Leader.IsValid() || Search.Leader.Get() != Suget.GetCompanionLeader()
		|| Search.Radius != Suget.GetCollisionComponent()->GetScaledSphereRadius()
		|| Search.Profile != Suget.GetCollisionComponent()->GetCollisionProfileName())
	{
		Search.Phase = EPingRoutePhase::Failed;
		return;
	}
	constexpr int32 MaximumNodes = 128;
	constexpr int32 MaximumPasses = 8;
	const float Clearance = Search.Radius + 15.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingRouteNode), false, &Suget);
	Params.AddIgnoredActor(Suget.GetCompanionLeader());
	const auto FinishSearch = [&Search]()
	{
		Search.RouteIndex = 0;
		Search.Phase = Search.BestRoute.IsEmpty() ? EPingRoutePhase::Failed : EPingRoutePhase::Validate;
	};
	const auto FinishPass = [&Search, &FinishSearch]()
	{
		++Search.Pass;
		if (Search.Pass >= MaximumPasses || Search.Nodes.Num() >= MaximumNodes || Search.NextBlockers.IsEmpty())
		{
			FinishSearch();
			return;
		}
		Swap(Search.Blockers, Search.NextBlockers);
		Search.NextBlockers.Reset();
		Search.BlockerIndex = 0;
		Search.PreviousNodeCount = Search.Nodes.Num();
		Search.Phase = EPingRoutePhase::Expand;
	};
	while (Search.IsActive() && Budget.HasWork())
	{
		--Budget.Operations;
		switch (Search.Phase)
		{
		case EPingRoutePhase::Direct:
		{
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			Search.Start = Suget.GetActorLocation();
			Search.Nodes[0] = Search.Start;
			FHitResult Hit;
			if (IsPingSegmentClear(Search.Start, Search.Goal, Hit))
			{
				Search.BestRoute.Add(Search.Goal);
				Search.Phase = EPingRoutePhase::Done;
			}
			else
			{
				Search.Blockers.Add(Hit.GetComponent());
				Search.Edges.Add(uint64(1), BIG_NUMBER);
				Search.Phase = EPingRoutePhase::AddNodes;
			}
			break;
		}
		case EPingRoutePhase::AddNodes:
		{
			if (Search.CandidateIndex >= Search.Candidates.Num() || Search.Nodes.Num() >= MaximumNodes)
			{
				Search.Candidates.Reset();
				Search.CandidateIndex = Search.CompareIndex = 0;
				Search.Phase = EPingRoutePhase::Expand;
				break;
			}
			const FVector& Point = Search.Candidates[Search.CandidateIndex];
			if (Search.CompareIndex < Search.Nodes.Num())
			{
				if (Search.Nodes[Search.CompareIndex++].Equals(Point, 1.0f))
				{
					++Search.CandidateIndex;
					Search.CompareIndex = 0;
				}
				break;
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			if (!GetWorld()->OverlapBlockingTestByProfile(Point, FQuat::Identity, Search.Profile,
				FCollisionShape::MakeSphere(Clearance), Params)) Search.Nodes.Add(Point);
			++Search.CandidateIndex;
			Search.CompareIndex = 0;
			break;
		}
		case EPingRoutePhase::Expand:
		{
			if (Search.BlockerIndex >= Search.Blockers.Num() || Search.Nodes.Num() >= MaximumNodes)
			{
				if (Search.Nodes.Num() == Search.PreviousNodeCount)
				{
					FinishSearch();
					break;
				}
				Search.Distances.Init(BIG_NUMBER, Search.Nodes.Num());
				Search.Previous.Init(INDEX_NONE, Search.Nodes.Num());
				Search.Visited.Init(false, Search.Nodes.Num());
				Search.Distances[0] = 0.0f;
				Search.Nearest = INDEX_NONE;
				Search.SelectIndex = 0;
				Search.Phase = EPingRoutePhase::Select;
				break;
			}
			const TWeakObjectPtr<UPrimitiveComponent> WeakBlocker = Search.Blockers[Search.BlockerIndex++];
			UPrimitiveComponent* Component = WeakBlocker.Get();
			if (!Component || Search.Expanded.Contains(WeakBlocker)) break;
			Search.Expanded.Add(WeakBlocker);
			const FVector Center = Component->Bounds.Origin;
			const FVector Extent = Component->Bounds.BoxExtent + FVector(Clearance);
			// Same 29 bounded face/edge/corner candidates as the synchronous planner.
			for (const FVector& Anchor : {Search.Start, Search.Goal})
			{
				const FVector Near(
					FMath::Clamp(Anchor.X, Center.X - Extent.X, Center.X + Extent.X),
					FMath::Clamp(Anchor.Y, Center.Y - Extent.Y, Center.Y + Extent.Y),
					FMath::Clamp(Anchor.Z, Center.Z - Extent.Z, Center.Z + Extent.Z));
				for (int32 Side : {-1, 1})
				{
					Search.Candidates.Add(FVector(Near.X, Near.Y, Center.Z + Side * Extent.Z));
					Search.Candidates.Add(FVector(Center.X + Side * Extent.X, Near.Y, Near.Z));
					Search.Candidates.Add(FVector(Near.X, Center.Y + Side * Extent.Y, Near.Z));
				}
			}
			for (int32 X : {-1, 1})
			{
				for (int32 Y : {-1, 1})
				{
					for (double Z : {Center.Z - Extent.Z, Center.Z + Extent.Z, Search.Start.Z, Search.Goal.Z})
					{
						Search.Candidates.Add(FVector(Center.X + X * Extent.X, Center.Y + Y * Extent.Y, Z));
					}
				}
			}
			Search.Candidates.Add(Center + FVector(0.0f, 0.0f, Extent.Z));
			Search.Phase = EPingRoutePhase::AddNodes;
			break;
		}
		case EPingRoutePhase::Select:
		{
			if (Search.SelectIndex < Search.Nodes.Num())
			{
				const int32 Index = Search.SelectIndex++;
				if (!Search.Visited[Index] && Search.Distances[Index] < BIG_NUMBER
					&& (Search.Nearest == INDEX_NONE || Search.Distances[Index] < Search.Distances[Search.Nearest])) Search.Nearest = Index;
				break;
			}
			if (Search.Nearest == INDEX_NONE) FinishPass();
			else if (Search.Nearest == 1)
			{
				if (Search.Distances[1] < Search.BestDistance)
				{
					Search.BestDistance = Search.Distances[1];
					Search.BestRoute.Reset();
					Search.RouteIndex = 1;
					Search.Phase = EPingRoutePhase::Reconstruct;
				}
				else FinishPass();
			}
			else
			{
				Search.Visited[Search.Nearest] = true;
				Search.RelaxIndex = 0;
				Search.Phase = EPingRoutePhase::Relax;
			}
			break;
		}
		case EPingRoutePhase::Relax:
		{
			if (Search.RelaxIndex >= Search.Nodes.Num())
			{
				Search.SelectIndex = 0;
				Search.Nearest = INDEX_NONE;
				Search.Phase = EPingRoutePhase::Select;
				break;
			}
			const int32 Index = Search.RelaxIndex;
			if (Search.Visited[Index]) { ++Search.RelaxIndex; break; }
			const uint64 Key = (static_cast<uint64>(FMath::Min(Search.Nearest, Index)) << 32)
				| static_cast<uint64>(FMath::Max(Search.Nearest, Index));
			float* Cost = Search.Edges.Find(Key);
			if (!Cost)
			{
				if (Budget.Queries <= 0) return;
				--Budget.Queries;
				FHitResult Hit;
				const bool bClear = IsPingSegmentClear(Search.Nodes[Search.Nearest], Search.Nodes[Index], Hit);
				Cost = &Search.Edges.Add(Key, bClear
					? static_cast<float>(FVector::Dist(Search.Nodes[Search.Nearest], Search.Nodes[Index])) : BIG_NUMBER);
				if (!bClear && Hit.GetComponent()) Search.NextBlockers.AddUnique(Hit.GetComponent());
			}
			const float Distance = Search.Distances[Search.Nearest] + *Cost;
			if (Distance < Search.Distances[Index])
			{
				Search.Distances[Index] = Distance;
				Search.Previous[Index] = Search.Nearest;
			}
			++Search.RelaxIndex;
			break;
		}
		case EPingRoutePhase::Reconstruct:
			if (Search.RouteIndex != 0)
			{
				Search.BestRoute.Add(Search.Nodes[Search.RouteIndex]);
				Search.RouteIndex = Search.Previous[Search.RouteIndex];
			}
			else
			{
				Algo::Reverse(Search.BestRoute);
				FinishPass();
			}
			break;
		case EPingRoutePhase::Validate:
		{
			if (Search.RouteIndex >= Search.BestRoute.Num())
			{
				Search.Phase = EPingRoutePhase::Commit;
				break;
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const FVector From = Search.RouteIndex == 0 ? Suget.GetActorLocation() : Search.BestRoute[Search.RouteIndex - 1];
			FHitResult Hit;
			if (!IsPingSegmentClear(From, Search.BestRoute[Search.RouteIndex], Hit)) Search.Phase = EPingRoutePhase::Failed;
			else ++Search.RouteIndex;
			break;
		}
		case EPingRoutePhase::Commit:
		{
			// The actor may have followed an old valid route while validation spanned frames.
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			FHitResult Hit;
			Search.Phase = IsPingSegmentClear(Suget.GetActorLocation(), Search.BestRoute[0], Hit)
				? EPingRoutePhase::Done : EPingRoutePhase::Failed;
			break;
		}
		default: return;
		}
	}
}
