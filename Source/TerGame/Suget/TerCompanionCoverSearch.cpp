#include "Suget/TerCompanionPeekCoverComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

// --- 탐색 예산 -----------------------------

bool UTerCompanionPeekCoverComponent::FSearchBudget::HasWork() const
{
	return Operations > 0 && FPlatformTime::Seconds() < Deadline;
}

// --- 탐색 취소와 종료 -----------------------------

void UTerCompanionPeekCoverComponent::CancelSearch()
{
	SearchStatus = ETerCompanionCoverSearchStatus::Idle;
	SearchReason.Reset();
	Search.Leader.Reset();
	Search.Threats.Reset();
	Search.Overlaps.Reset();
	Search.Seen.Reset();
	Search.Components.Reset();
	Search.ComponentLocations.Reset();
	Search.RankedComponent.Component.Reset();
	SearchCandidates.Reset();
	SearchBase = FTerCompanionPeekCoverResult();
	SearchCandidate = FTerCompanionPeekCoverResult();
}

void UTerCompanionPeekCoverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelSearch();
	Search = FSearchState();
	SearchCandidates.Empty();
	GeometryCache.Empty();
	DebugRows.Empty();
	Super::EndPlay(EndPlayReason);
}

// --- 탐색 초기화, 실행 및 결과 조회 -----------------------------

void UTerCompanionPeekCoverComponent::BeginContext(AActor* LeaderActor, const TArray<AActor*>& ThreatActors)
{
	CancelSearch();
	DebugRows.Reset();
	DebugCandidateNumber = 0;
	if (!GetWorld() || !IsValid(GetOwner()) || !IsValid(LeaderActor))
	{
		FinishSearch(false, TEXT("COVER/PLAYER GONE"));
		return;
	}
	Search.Leader = LeaderActor;
	Search.Origin = GetOwner()->GetActorLocation();
	Search.LeaderOrigin = LeaderActor->GetActorLocation();
	Search.Radius = GetCollisionRadius();
	Search.BodyRadius = GetBodyRadius();
	Search.SearchRange = SearchRadius;
	Search.LeaderRange = MaximumLeaderDistance;
	Search.MinimumHeight = MinimumCoverHeight;
	Search.VerticalRange = MaximumVerticalOffset;
	Search.Gap = CoverSurfaceGap;
	Search.Lean = PeekLeanAngle;
	Search.Arrival = ArrivalTolerance;
	Search.ComponentLimit = FMath::Max(0, MaxCandidateComponents);
	Search.DiscoveryParams = FCollisionQueryParams(SCENE_QUERY_STAT(TerCoverSearch), false, GetOwner());
	Search.PlayerParams = FCollisionQueryParams(SCENE_QUERY_STAT(TerCoverPlayerSight), false, GetOwner());
	Search.BodyParams = FCollisionQueryParams(SCENE_QUERY_STAT(TerCoverBodySight), false, GetOwner());
	Search.DiscoveryParams.AddIgnoredActor(LeaderActor);
	Search.PlayerParams.AddIgnoredActor(LeaderActor);
	Search.BodyParams.AddIgnoredActor(LeaderActor);
	int32 Closest = INDEX_NONE;
	float ClosestDistance = BIG_NUMBER;
	for (AActor* Threat : ThreatActors)
	{
		if (!IsValid(Threat) || Search.Threats.Contains(TWeakObjectPtr<AActor>(Threat))) continue;
		Search.Threats.Add(Threat);
		Search.DiscoveryParams.AddIgnoredActor(Threat);
		Search.PlayerParams.AddIgnoredActor(Threat);
		Search.BodyParams.AddIgnoredActor(Threat);
		const float Distance = FVector::DistSquared(Search.Origin, Threat->GetActorLocation());
		if (Distance < ClosestDistance) { ClosestDistance = Distance; Closest = Search.Threats.Num() - 1; }
	}
	// Proximity is only an evaluation-order hint. Every valid threat still has to pass.
	if (Closest != INDEX_NONE) Search.Threats.Swap(0, Closest);
	Search.OverlapIndex = Search.RankIndex = Search.ComponentIndex = 0;
	Search.FaceIndex = Search.ThreatIndex = Search.PointIndex = Search.RouteIndex = 0;
	Search.bValidationOnly = Search.bFinalCheck = Search.bUseActualLocation = Search.bCheckMoveTarget = false;
	SearchStatus = ETerCompanionCoverSearchStatus::Pending;
	SearchReason = TEXT("PENDING");
}

void UTerCompanionPeekCoverComponent::BeginSearch(AActor* LeaderActor, const TArray<AActor*>& ThreatActors)
{
	BeginContext(LeaderActor, ThreatActors);
	Search.Phase = ESearchPhase::Discover;
}

void UTerCompanionPeekCoverComponent::BeginValidation(const FTerCompanionPeekCoverResult& Cover,
	AActor* LeaderActor, const TArray<AActor*>& ThreatActors, bool bUseActualLocation, const FVector* MoveTarget)
{
	BeginContext(LeaderActor, ThreatActors);
	if (SearchStatus != ETerCompanionCoverSearchStatus::Pending) return;
	Search.bValidationOnly = true;
	Search.bUseActualLocation = bUseActualLocation;
	Search.bCheckMoveTarget = MoveTarget != nullptr;
	if (MoveTarget) Search.MoveTarget = *MoveTarget;
	SearchCandidate = Cover;
	StartCandidateValidation();
}

ETerCompanionCoverSearchStatus UTerCompanionPeekCoverComponent::AdvanceSearch()
{
	FSearchBudget Budget;
	Budget.Deadline = FPlatformTime::Seconds() + 0.00075;
	AdvanceSearch(Budget);
	return SearchStatus;
}

bool UTerCompanionPeekCoverComponent::GetSearchResult(FTerCompanionPeekCoverResult& OutResult) const
{
	OutResult = FTerCompanionPeekCoverResult();
	if (SearchStatus != ETerCompanionCoverSearchStatus::Found || !IsSearchGeometryCurrent(SearchCandidate)) return false;
	OutResult = SearchCandidate;
	return true;
}

// --- 후보 검증 및 탐색 결과 확정 -----------------------------

bool UTerCompanionPeekCoverComponent::IsSearchGeometryCurrent(const FTerCompanionPeekCoverResult& Cover) const
{
	if (!Search.Leader.IsValid() || !IsValid(Cover.CoverActor) || !IsValid(Cover.CoverComponent)
		|| !Cover.CoverComponent->GetComponentTransform().Equals(Cover.CoverTransform, 0.1f)) return false;
	const FBoxSphereBounds Bounds = Cover.CoverComponent->GetLocalBounds();
	return Bounds.Origin == Cover.CoverLocalOrigin && Bounds.BoxExtent == Cover.CoverLocalExtent;
}

void UTerCompanionPeekCoverComponent::FinishSearch(bool bFound, const TCHAR* Reason)
{
	SearchStatus = bFound ? ETerCompanionCoverSearchStatus::Found : ETerCompanionCoverSearchStatus::Failed;
	SearchReason = Reason;
	SearchCandidate.bFoundCover = bFound;
	if (bDebugEnabled) DebugReport(SearchReason);
}

void UTerCompanionPeekCoverComponent::RejectSearchCandidate(const TCHAR* Reason)
{
	SearchReason = Reason;
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		const FString Row = FString::Printf(TEXT("P%d %s/%s %s"), ++DebugCandidateNumber,
			*GetNameSafe(SearchCandidate.CoverActor), *GetNameSafe(SearchCandidate.CoverComponent), Reason);
		DebugRows.Add(Row);
		DebugLabel(SearchCandidate.HideLocation, *Row, FColor::Red);
	}
#endif
	if (Search.bValidationOnly) FinishSearch(false, Reason);
	else { Search.bFinalCheck = false; Search.Phase = ESearchPhase::NextCandidate; }
}

void UTerCompanionPeekCoverComponent::StartCandidateValidation()
{
	Search.CheckLocation = Search.bValidationOnly && Search.bUseActualLocation
		? GetOwner()->GetActorLocation() : SearchCandidate.HideLocation;
	Search.ThreatIndex = Search.PointIndex = 0;
	Search.Phase = ESearchPhase::Player;
}

// --- 엄폐 지형 캐시 및 후보 생성 -----------------------------

bool UTerCompanionPeekCoverComponent::GetCoverGeometry(UPrimitiveComponent* Component, FTerCompanionPeekCoverResult& OutBase)
{
	if (!IsValid(Component)) return false;
	const FBoxSphereBounds Bounds = Component->GetLocalBounds();
	const FTransform Transform = Component->GetComponentTransform();
	FGeometryCache* Cached = nullptr;
	const bool bStatic = Component->Mobility == EComponentMobility::Static;
	if (bStatic)
	{
		Cached = GeometryCache.FindByPredicate([Component](const FGeometryCache& Entry) { return Entry.Component.Get() == Component; });
	}
	FGeometryCache Geometry;
	if (Cached && Cached->Transform.Equals(Transform, 0.0f) && Cached->LocalOrigin == Bounds.Origin && Cached->LocalExtent == Bounds.BoxExtent)
	{
		Geometry = *Cached;
	}
	else
	{
		Geometry.Component = Component;
		Geometry.Transform = Transform;
		Geometry.LocalOrigin = Bounds.Origin;
		Geometry.LocalExtent = Bounds.BoxExtent;
		Geometry.Center = Transform.TransformPosition(Bounds.Origin);
		Geometry.AxisX = Transform.TransformVectorNoScale(FVector::ForwardVector).GetSafeNormal2D();
		Geometry.AxisY = FVector(-Geometry.AxisX.Y, Geometry.AxisX.X, 0.0f);
		Geometry.HalfExtent = FVector2D::ZeroVector;
		if (Geometry.AxisX.IsNearlyZero()) return false;
		for (int32 X : {-1, 1}) for (int32 Y : {-1, 1}) for (int32 Z : {-1, 1})
		{
			const FVector Corner = Transform.TransformPosition(Bounds.Origin + Bounds.BoxExtent * FVector(X, Y, Z)) - Geometry.Center;
			Geometry.HalfExtent.X = FMath::Max(Geometry.HalfExtent.X, FMath::Abs(FVector::DotProduct(Corner, Geometry.AxisX)));
			Geometry.HalfExtent.Y = FMath::Max(Geometry.HalfExtent.Y, FMath::Abs(FVector::DotProduct(Corner, Geometry.AxisY)));
		}
		if (bStatic)
		{
			if (Cached) *Cached = Geometry;
			else if (GeometryCache.Num() < 32) GeometryCache.Add(Geometry);
			else GeometryCache[NextGeometryCacheSlot++ % 32] = Geometry;
		}
	}
	OutBase = FTerCompanionPeekCoverResult();
	OutBase.CoverActor = Component->GetOwner();
	OutBase.CoverComponent = Component;
	OutBase.CoverTransform = Transform;
	OutBase.CoverLocalOrigin = Bounds.Origin;
	OutBase.CoverLocalExtent = Bounds.BoxExtent;
	OutBase.CoverCenter = Geometry.Center;
	OutBase.AxisX = Geometry.AxisX;
	OutBase.AxisY = Geometry.AxisY;
	OutBase.HalfExtent = Geometry.HalfExtent;
	return true;
}

FTerCompanionPeekCoverResult UTerCompanionPeekCoverComponent::MakeSearchCandidate(float Offset) const
{
	FTerCompanionPeekCoverResult Candidate = SearchBase;
	Candidate.HideLocation = Search.FaceCenter + Search.SideDirection * Offset;
	Candidate.BodyOffset = -Search.Outward * Search.BodyRadius * 0.55f - Search.SideDirection * Search.BodyRadius * 0.4f;
	const FVector FacingPlayer = (GetObservationTarget(Search.Leader.Get()) - Candidate.HideLocation).GetSafeNormal2D();
	const FVector PlayerRight(-FacingPlayer.Y, FacingPlayer.X, 0.0f);
	Candidate.PeekDirection = FVector::DotProduct(Search.SideDirection, PlayerRight) < 0.0f
		? ETerCompanionPeekDirection::Left : ETerCompanionPeekDirection::Right;
	Candidate.PeekOffset = GetPeekOffset(Candidate, Search.Leader.Get(), Candidate.HideLocation, Search.BodyRadius);
	return Candidate;
}

void UTerCompanionPeekCoverComponent::QueueSearchCandidate(const FTerCompanionPeekCoverResult& Candidate)
{
	if (FVector::DistSquared2D(Candidate.HideLocation, Search.LeaderOrigin) > FMath::Square(Search.LeaderRange)) return;
	// Only exact duplicates are removed before validation: nearby points can have different validity.
	if (Search.ComponentLocations.Contains(Candidate.HideLocation)) return;
	Search.ComponentLocations.Add(Candidate.HideLocation);
	SearchCandidates.HeapPush(Candidate, [this](const FTerCompanionPeekCoverResult& Left, const FTerCompanionPeekCoverResult& Right)
	{
		return FVector::DistSquared(Search.Origin, Left.HideLocation) < FVector::DistSquared(Search.Origin, Right.HideLocation);
	});
}

// --- 프레임 분할 탐색 단계 -----------------------------

void UTerCompanionPeekCoverComponent::AdvanceSearch(FSearchBudget& Budget)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(SugetCoverSearchSlice);
	if (SearchStatus != ETerCompanionCoverSearchStatus::Pending) return;
	if (!GetWorld() || !IsValid(GetOwner()) || !Search.Leader.IsValid())
	{
		FinishSearch(false, TEXT("COVER/PLAYER GONE"));
		return;
	}
	if (GetCollisionRadius() != Search.Radius || SearchRadius != Search.SearchRange || MaximumLeaderDistance != Search.LeaderRange
		|| MinimumCoverHeight != Search.MinimumHeight || MaximumVerticalOffset != Search.VerticalRange || CoverSurfaceGap != Search.Gap
		|| PeekLeanAngle != Search.Lean || ArrivalTolerance != Search.Arrival || FMath::Max(0, MaxCandidateComponents) != Search.ComponentLimit)
	{
		FinishSearch(false, TEXT("SETTINGS CHANGED"));
		return;
	}
	const auto CandidateOrder = [this](const FTerCompanionPeekCoverResult& Left, const FTerCompanionPeekCoverResult& Right)
	{
		return FVector::DistSquared(Search.Origin, Left.HideLocation) < FVector::DistSquared(Search.Origin, Right.HideLocation);
	};
	while (SearchStatus == ETerCompanionCoverSearchStatus::Pending && Budget.HasWork())
	{
		--Budget.Operations;
		if (Search.Phase >= ESearchPhase::Face && Search.Phase <= ESearchPhase::Emit
			&& !IsSearchGeometryCurrent(SearchBase))
		{
			Search.Phase = ESearchPhase::Component;
			continue;
		}
		if (Search.Phase >= ESearchPhase::Player && !IsSearchGeometryCurrent(SearchCandidate))
		{
			RejectSearchCandidate(TEXT("COVER MOVED/GONE"));
			continue;
		}
		switch (Search.Phase)
		{
		case ESearchPhase::Discover:
		{
			if (Search.ComponentLimit == 0) { FinishSearch(false, TEXT("NO COVER")); break; }
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			FCollisionObjectQueryParams Objects;
			Objects.AddObjectTypesToQuery(ECC_WorldStatic);
			Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
			GetWorld()->OverlapMultiByObjectType(Search.Overlaps, Search.LeaderOrigin, FQuat::Identity,
				Objects, FCollisionShape::MakeSphere(Search.SearchRange), Search.DiscoveryParams);
			Search.Phase = ESearchPhase::Collect;
			break;
		}
		case ESearchPhase::Collect:
		{
			if (Search.OverlapIndex >= Search.Overlaps.Num()) { Search.Phase = ESearchPhase::Component; break; }
			UPrimitiveComponent* Component = Search.Overlaps[Search.OverlapIndex].GetComponent();
			if (!IsValid(Component) || Search.Seen.Contains(TWeakObjectPtr<UPrimitiveComponent>(Component))
				|| Component->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block
				|| Component->Bounds.BoxExtent.Z * 2.0f < Search.MinimumHeight)
			{
				++Search.OverlapIndex;
				break;
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			Search.Seen.Add(Component);
			FVector ClosestPoint;
			const float Distance = Component->GetClosestPointOnCollision(Search.Origin, ClosestPoint);
			Search.RankedComponent.Component = Component;
			Search.RankedComponent.Distance = Distance >= 0.0f ? FVector::DistSquared(Search.Origin, ClosestPoint)
				: FVector::DistSquared(Search.Origin, Component->Bounds.Origin);
			++Search.OverlapIndex;
			Search.RankIndex = 0;
			Search.Phase = ESearchPhase::RankComponent;
			break;
		}
		case ESearchPhase::RankComponent:
			if (Search.RankIndex < Search.Components.Num()
				&& Search.Components[Search.RankIndex].Distance <= Search.RankedComponent.Distance) ++Search.RankIndex;
			else
			{
				if (Search.RankIndex < Search.ComponentLimit)
				{
					Search.Components.Insert(Search.RankedComponent, Search.RankIndex);
					if (Search.Components.Num() > Search.ComponentLimit) Search.Components.Pop(EAllowShrinking::No);
				}
				Search.Phase = ESearchPhase::Collect;
			}
			break;
		case ESearchPhase::Component:
			if (Search.ComponentIndex >= Search.Components.Num()) { Search.Phase = ESearchPhase::NextCandidate; break; }
			if (GetCoverGeometry(Search.Components[Search.ComponentIndex++].Component.Get(), SearchBase))
			{
				Search.FaceIndex = 0;
				Search.ComponentLocations.Reset();
				Search.Phase = ESearchPhase::Face;
			}
			break;
		case ESearchPhase::Face:
		{
			if (Search.FaceIndex >= 2)
			{
				Search.Phase = ESearchPhase::Component;
				break;
			}
			const FVector Axis = Search.FaceIndex == 0 ? SearchBase.AxisX : SearchBase.AxisY;
			const FVector Tangent = Search.FaceIndex == 0 ? SearchBase.AxisY : SearchBase.AxisX;
			const float NormalExtent = Search.FaceIndex == 0 ? SearchBase.HalfExtent.X : SearchBase.HalfExtent.Y;
			Search.TangentExtent = Search.FaceIndex == 0 ? SearchBase.HalfExtent.Y : SearchBase.HalfExtent.X;
			const float Clearance = Search.Radius + Search.Gap + Search.Arrival;
			Search.Outward = Axis * (FVector::DotProduct(Search.LeaderOrigin - SearchBase.CoverCenter, Axis) >= 0.0f ? -1.0f : 1.0f);
			Search.FaceCenter = SearchBase.CoverCenter + Search.Outward * (NormalExtent + Clearance);
			Search.FaceCenter.Z = Search.Origin.Z;
			const float Top = SearchBase.CoverComponent->Bounds.Origin.Z + SearchBase.CoverComponent->Bounds.BoxExtent.Z;
			const float Bottom = SearchBase.CoverComponent->Bounds.Origin.Z - SearchBase.CoverComponent->Bounds.BoxExtent.Z;
			if (Top >= Search.Origin.Z + Search.BodyRadius && Bottom <= Search.Origin.Z - Search.BodyRadius)
			{
				Search.Side = -1;
				Search.SideDirection = -Tangent;
				Search.Phase = ESearchPhase::SideStart;
			}
			else
			{
				if (Top < Search.Origin.Z + Search.BodyRadius && Top > Search.Origin.Z - Search.VerticalRange)
				{
					FTerCompanionPeekCoverResult Candidate = SearchBase;
					Candidate.HideLocation = Search.FaceCenter;
					Candidate.HideLocation.Z = Top;
					Candidate.BodyOffset = -Search.Outward * Search.BodyRadius * 0.5f - FVector::UpVector * Search.BodyRadius * 0.6f;
					Candidate.PeekOffset = FVector::UpVector * Search.BodyRadius * 0.8f;
					Candidate.PeekDirection = ETerCompanionPeekDirection::Above;
					QueueSearchCandidate(Candidate);
				}
				++Search.FaceIndex;
			}
			break;
		}
		case ESearchPhase::SideStart:
		{
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			FHitResult Hit;
			const FVector Eye = GetObservationTarget(Search.Leader.Get());
			Search.bPreviousVisible = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Search.FaceCenter, ECC_Visibility, Search.PlayerParams);
			DebugTrace(Eye, Search.FaceCenter, Hit, TEXT("SIDE START"), FColor::Magenta);
			Search.PreviousOffset = 0.0f;
			Search.SampleIndex = 1;
			Search.Phase = ESearchPhase::Sample;
			break;
		}
		case ESearchPhase::Sample:
		{
			if (Search.SampleIndex > 4)
			{
				if (Search.Side == -1) { Search.Side = 1; Search.SideDirection = -Search.SideDirection; Search.Phase = ESearchPhase::SideStart; }
				else { ++Search.FaceIndex; Search.Phase = ESearchPhase::Face; }
				break;
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			Search.SampleOffset = (Search.TangentExtent + Search.Radius + Search.Gap + Search.Arrival + Search.BodyRadius) * Search.SampleIndex / 4.0f;
			FHitResult Hit;
			const FVector Target = Search.FaceCenter + Search.SideDirection * Search.SampleOffset;
			const FVector Eye = GetObservationTarget(Search.Leader.Get());
			const bool bVisible = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Search.PlayerParams);
			DebugTrace(Eye, Target, Hit, TEXT("SIDE SAMPLE"), FColor::Magenta);
			if (bVisible)
			{
				Search.Low = Search.PreviousOffset;
				Search.High = Search.bPreviousVisible ? Search.PreviousOffset : Search.SampleOffset;
				Search.RefineIndex = 0;
				Search.Phase = Search.bPreviousVisible ? ESearchPhase::Emit : ESearchPhase::Refine;
			}
			else { Search.PreviousOffset = Search.SampleOffset; Search.bPreviousVisible = false; ++Search.SampleIndex; }
			break;
		}
		case ESearchPhase::Refine:
		{
			if (Search.RefineIndex >= 7) { Search.Phase = ESearchPhase::Emit; break; }
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const float Middle = (Search.Low + Search.High) * 0.5f;
			FHitResult Hit;
			const FVector Target = Search.FaceCenter + Search.SideDirection * Middle;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, GetObservationTarget(Search.Leader.Get()), Target, ECC_Visibility, Search.PlayerParams)) Search.High = Middle;
			else Search.Low = Middle;
			++Search.RefineIndex;
			break;
		}
		case ESearchPhase::Emit:
		{
			const float MinimumOffset = Search.High + Search.Arrival + 1.0f;
			QueueSearchCandidate(MakeSearchCandidate(MinimumOffset));
			const float NearestOffset = FMath::Clamp(static_cast<float>(FVector::DotProduct(Search.Origin - Search.FaceCenter, Search.SideDirection)),
				MinimumOffset, FMath::Max(MinimumOffset, Search.SampleOffset));
			if (NearestOffset > MinimumOffset + 1.0f) QueueSearchCandidate(MakeSearchCandidate(NearestOffset));
			Search.PreviousOffset = Search.SampleOffset;
			Search.bPreviousVisible = true;
			++Search.SampleIndex;
			Search.Phase = ESearchPhase::Sample;
			break;
		}
		case ESearchPhase::NextCandidate:
			if (SearchCandidates.IsEmpty()) { FinishSearch(false, TEXT("NO COVER -> FLEE")); break; }
			SearchCandidates.HeapPop(SearchCandidate, CandidateOrder, EAllowShrinking::No);
			Search.bFinalCheck = false;
			StartCandidateValidation();
			break;
		case ESearchPhase::Player:
		{
			if (FVector::DistSquared2D(Search.CheckLocation, Search.Leader->GetActorLocation()) > FMath::Square(Search.LeaderRange))
			{
				RejectSearchCandidate(TEXT("PLAYER TOO FAR"));
				break;
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			FHitResult Hit;
			const FVector Target = GetObservationTarget(Search.Leader.Get());
			const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Target, Search.CheckLocation, ECC_Visibility, Search.PlayerParams);
			DebugTrace(Target, Search.CheckLocation, Hit, TEXT("PLAYER SIGHT CENTER"), FColor::Magenta);
			if (bBlocked) RejectSearchCandidate(TEXT("PLAYER SIGHT BLOCKED"));
			else Search.Phase = ESearchPhase::Body;
			break;
		}
		case ESearchPhase::Body:
		{
			if (Search.ThreatIndex >= Search.Threats.Num()) { Search.Phase = ESearchPhase::Position; break; }
			AActor* Threat = Search.Threats[Search.ThreatIndex].Get();
			if (!IsValid(Threat)) { ++Search.ThreatIndex; Search.PointIndex = 0; break; }
			if (Search.PointIndex == 0)
			{
				Search.ThreatView = GetObservationTarget(Threat);
				const FVector Facing = (Search.ThreatView - Search.CheckLocation).GetSafeNormal2D();
				Search.BodyRight = FVector(-Facing.Y, Facing.X, 0.0f);
			}
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const FVector Points[] = { Search.CheckLocation,
				Search.CheckLocation + FVector::UpVector * Search.BodyRadius, Search.CheckLocation - FVector::UpVector * Search.BodyRadius,
				Search.CheckLocation - Search.BodyRight * Search.BodyRadius, Search.CheckLocation + Search.BodyRight * Search.BodyRadius };
			FHitResult Hit;
			GetWorld()->LineTraceSingleByChannel(Hit, Search.ThreatView, Points[Search.PointIndex], ECC_Visibility, Search.BodyParams);
			DebugTrace(Search.ThreatView, Points[Search.PointIndex], Hit, TEXT("BODY SIGHT"), FColor::Cyan);
			if (Hit.IsValidBlockingHit()) { ++Search.ThreatIndex; Search.PointIndex = 0; }
			else if (++Search.PointIndex == 5) RejectSearchCandidate(TEXT("BODY FULLY EXPOSED"));
			break;
		}
		case ESearchPhase::Position:
		{
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCoverPosition), false, GetOwner());
			if (GetWorld()->OverlapBlockingTestByChannel(Search.CheckLocation, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Search.Radius), Params))
			{
				RejectSearchCandidate(TEXT("BODY COLLISION"));
				break;
			}
			if (Search.bValidationOnly)
			{
				if (Search.bCheckMoveTarget) Search.Phase = ESearchPhase::RouteValidate;
				else FinishSearch(true, TEXT("KEEP"));
			}
			else if (Search.bFinalCheck) { Search.RouteIndex = 0; Search.Phase = ESearchPhase::RouteValidate; }
			else Search.Phase = ESearchPhase::RouteDirect;
			break;
		}
		case ESearchPhase::RouteDirect:
		{
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const FVector Start = GetOwner()->GetActorLocation();
			if (IsMoveSegmentClear(Start, SearchCandidate.HideLocation))
			{
				SearchCandidate.MoveWaypoints = { SearchCandidate.HideLocation };
				Search.bFinalCheck = true;
				StartCandidateValidation();
				break;
			}
			Search.RouteNodes[0] = Start;
			Search.RouteNodes[1] = SearchCandidate.HideLocation;
			const float Clearance = Search.Radius + Search.Gap + 15.0f;
			int32 Index = 2;
			for (int32 X : {-1, 1}) for (int32 Y : {-1, 1})
			{
				FVector Corner = SearchCandidate.CoverCenter + SearchCandidate.AxisX * X * (SearchCandidate.HalfExtent.X + Clearance)
					+ SearchCandidate.AxisY * Y * (SearchCandidate.HalfExtent.Y + Clearance);
				Corner.Z = SearchCandidate.HideLocation.Z;
				Search.RouteNodes[Index++] = Corner;
			}
			Search.RouteEdges[0][1] = Search.RouteEdges[1][0] = BIG_NUMBER;
			for (int32 Node = 0; Node < 6; ++Node) Search.RouteEdges[Node][Node] = 0.0f;
			Search.EdgeA = 0; Search.EdgeB = 1;
			Search.Phase = ESearchPhase::RouteEdges;
			break;
		}
		case ESearchPhase::RouteEdges:
		{
			if (Search.EdgeA >= 5) { Search.Phase = ESearchPhase::RouteSolve; break; }
			if (Search.EdgeB >= 6) { ++Search.EdgeA; Search.EdgeB = Search.EdgeA + 1; break; }
			if (Search.EdgeA == 0 && Search.EdgeB == 1) { ++Search.EdgeB; break; }
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const int32 A = Search.EdgeA, B = Search.EdgeB++;
			Search.RouteEdges[A][B] = Search.RouteEdges[B][A] = IsMoveSegmentClear(Search.RouteNodes[A], Search.RouteNodes[B])
				? FVector::Dist(Search.RouteNodes[A], Search.RouteNodes[B]) : BIG_NUMBER;
			break;
		}
		case ESearchPhase::RouteSolve:
		{
			float Distances[6] = {0.0f, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER};
			int32 Previous[6] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
			bool Visited[6] = {};
			bool bFound = false;
			for (int32 Step = 0; Step < 6; ++Step)
			{
				int32 Nearest = INDEX_NONE;
				for (int32 Index = 0; Index < 6; ++Index)
					if (!Visited[Index] && Distances[Index] < BIG_NUMBER && (Nearest == INDEX_NONE || Distances[Index] < Distances[Nearest])) Nearest = Index;
				if (Nearest == INDEX_NONE) break;
				if (Nearest == 1)
				{
					TArray<FVector, TInlineAllocator<6>> Reversed;
					for (int32 Index = 1; Index != 0; Index = Previous[Index]) Reversed.Add(Search.RouteNodes[Index]);
					SearchCandidate.MoveWaypoints.Reset();
					for (int32 Index = Reversed.Num() - 1; Index >= 0; --Index) SearchCandidate.MoveWaypoints.Add(Reversed[Index]);
					bFound = true;
					break;
				}
				Visited[Nearest] = true;
				for (int32 Index = 0; Index < 6; ++Index)
				{
					const float Distance = Distances[Nearest] + Search.RouteEdges[Nearest][Index];
					if (!Visited[Index] && Distance < Distances[Index]) { Distances[Index] = Distance; Previous[Index] = Nearest; }
				}
			}
			if (!bFound) RejectSearchCandidate(TEXT("NO ROUTE"));
			else { Search.bFinalCheck = true; StartCandidateValidation(); }
			break;
		}
		case ESearchPhase::RouteValidate:
		{
			if (!Search.bValidationOnly && Search.RouteIndex >= SearchCandidate.MoveWaypoints.Num()) { Search.Phase = ESearchPhase::Commit; break; }
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			const FVector From = Search.bValidationOnly || Search.RouteIndex == 0 ? GetOwner()->GetActorLocation()
				: SearchCandidate.MoveWaypoints[Search.RouteIndex - 1];
			const FVector To = Search.bValidationOnly ? Search.MoveTarget : SearchCandidate.MoveWaypoints[Search.RouteIndex];
			if (!IsMoveSegmentClear(From, To)) RejectSearchCandidate(TEXT("MOVE ROUTE BLOCKED"));
			else if (Search.bValidationOnly) FinishSearch(true, TEXT("KEEP"));
			else ++Search.RouteIndex;
			break;
		}
		case ESearchPhase::Commit:
		{
			if (GetBodyRadius() != Search.BodyRadius) { FinishSearch(false, TEXT("BODY CHANGED")); break; }
			if (Budget.Queries <= 0) return;
			--Budget.Queries;
			if (!IsMoveSegmentClear(GetOwner()->GetActorLocation(), SearchCandidate.MoveWaypoints[0])) RejectSearchCandidate(TEXT("MOVE ROUTE BLOCKED"));
			else
			{
				if (bDebugEnabled) DebugLabel(SearchCandidate.HideLocation, TEXT("SELECTED: nearest to Suget"), FColor::Green);
				FinishSearch(true, TEXT("FOUND COVER"));
			}
			break;
		}
		}
	}
}
