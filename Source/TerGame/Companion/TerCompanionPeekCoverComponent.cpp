// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerCompanionPeekCoverComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerCompanionCover, Log, All);

namespace TerCompanionCoverPrivate
{
	constexpr float DebugDuration = 1.0f;
}

UTerCompanionPeekCoverComponent::UTerCompanionPeekCoverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCompanionPeekCoverComponent::SetDebugEnabled(bool bEnabled)
{
	bDebugEnabled = bEnabled;
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (!bEnabled && GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
}

float UTerCompanionPeekCoverComponent::GetCollisionRadius() const
{
	float Radius = 0.0f;
	float HalfHeight = 0.0f;
	GetOwner()->GetSimpleCollisionCylinder(Radius, HalfHeight);
	return FMath::Max(Radius, 1.0f);
}

float UTerCompanionPeekCoverComponent::GetBodyRadius() const
{
	// Wings and animation bounds must not change the spherical body's cover samples.
	TArray<USkeletalMeshComponent*> SkeletalMeshes;
	GetOwner()->GetComponents<USkeletalMeshComponent>(SkeletalMeshes);
	for (const USkeletalMeshComponent* Mesh : SkeletalMeshes)
	{
		if (Mesh->IsVisible() && Mesh->GetSkeletalMeshAsset())
		{
			return GetCollisionRadius();
		}
	}

	// Use the visible body, excluding awareness and other collision volumes.
	TArray<UStaticMeshComponent*> Meshes;
	GetOwner()->GetComponents<UStaticMeshComponent>(Meshes);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->IsVisible() && Mesh->GetStaticMesh())
		{
			FVector LocalMin;
			FVector LocalMax;
			Mesh->GetLocalBounds(LocalMin, LocalMax);
			const FVector Extent = (LocalMax - LocalMin) * 0.5f * Mesh->GetComponentScale().GetAbs();
			return FMath::Max(1.0f, static_cast<float>(FMath::Min3(Extent.X, Extent.Y, Extent.Z)));
		}
	}
	return GetCollisionRadius();
}

FVector UTerCompanionPeekCoverComponent::GetObservationTarget(const AActor* Actor) const
{
	// Actor torso, never the player's camera.
	float Radius = 0.0f;
	float HalfHeight = 0.0f;
	Actor->GetSimpleCollisionCylinder(Radius, HalfHeight);
	return Actor->GetActorLocation() + FVector::UpVector * HalfHeight * 0.5f;
}

FVector UTerCompanionPeekCoverComponent::GetPeekOffset(const FTerCompanionPeekCoverResult& Cover,
	AActor* LeaderActor, const FVector& Location) const
{
	const float Radius = GetBodyRadius();
	if (Cover.PeekDirection == ETerCompanionPeekDirection::Above)
	{
		return FVector::UpVector * Radius * 0.8f;
	}
	const FVector FacingPlayer = (GetObservationTarget(LeaderActor) - Location).GetSafeNormal2D();
	const FVector PlayerRight(-FacingPlayer.Y, FacingPlayer.X, 0.0f);
	const float Side = Cover.PeekDirection == ETerCompanionPeekDirection::Left ? -1.0f : 1.0f;
	const float Angle = FMath::DegreesToRadians(PeekLeanAngle);
	return PlayerRight * Side * Radius * FMath::Sin(Angle) + FVector::UpVector * Radius * FMath::Cos(Angle);
}

bool UTerCompanionPeekCoverComponent::IsPlayerVisible(const FVector& CenterLocation,
	AActor* LeaderActor, const TArray<AActor*>& ThreatActors) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCoverPlayerSight), false, GetOwner());
	Params.AddIgnoredActor(LeaderActor);
	Params.AddIgnoredActors(ThreatActors);
	FHitResult Hit;
	const FVector Target = GetObservationTarget(LeaderActor);
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Target, CenterLocation, ECC_Visibility, Params);
	DebugTrace(Target, CenterLocation, Hit, TEXT("PLAYER SIGHT CENTER"), FColor::Magenta);
	return !bBlocked;
}

bool UTerCompanionPeekCoverComponent::IsCoverValid(const FTerCompanionPeekCoverResult& Cover,
	AActor* LeaderActor, const TArray<AActor*>& ThreatActors, bool bUseActualLocation, FString& OutReason) const
{
	OutReason = TEXT("KEEP");
	if (!IsValid(LeaderActor) || !IsValid(Cover.CoverActor) || !IsValid(Cover.CoverComponent))
	{
		OutReason = TEXT("COVER/PLAYER GONE");
		return false;
	}
	if (!Cover.CoverComponent->GetComponentTransform().Equals(Cover.CoverTransform, 0.1f))
	{
		OutReason = TEXT("COVER MOVED");
		return false;
	}

	const FVector Location = bUseActualLocation ? GetOwner()->GetActorLocation() : Cover.HideLocation;
	if (FVector::DistSquared2D(Location, LeaderActor->GetActorLocation()) > FMath::Square(MaximumLeaderDistance))
	{
		OutReason = TEXT("PLAYER TOO FAR");
		return false;
	}
	if (!IsPlayerVisible(Location, LeaderActor, ThreatActors))
	{
		OutReason = TEXT("PLAYER SIGHT BLOCKED");
		return false;
	}

	FCollisionQueryParams BodyParams(SCENE_QUERY_STAT(TerCoverBodySight), false, GetOwner());
	BodyParams.AddIgnoredActor(LeaderActor);
	BodyParams.AddIgnoredActors(ThreatActors);
	const float BodyRadius = GetBodyRadius();
	for (const AActor* Threat : ThreatActors)
	{
		if (!IsValid(Threat))
		{
			continue;
		}
		const FVector ThreatView = GetObservationTarget(Threat);
		const FVector FacingThreat = (ThreatView - Location).GetSafeNormal2D();
		const FVector BodyRight(-FacingThreat.Y, FacingThreat.X, 0.0f);
		const FVector BodyPoints[] = {
			Location,
			Location + FVector::UpVector * BodyRadius,
			Location - FVector::UpVector * BodyRadius,
			Location - BodyRight * BodyRadius,
			Location + BodyRight * BodyRadius
		};
		const TCHAR* PointLabels[] = { TEXT("BODY CENTER"), TEXT("BODY TOP"), TEXT("BODY BOTTOM"),
			TEXT("BODY LEFT"), TEXT("BODY RIGHT") };
		bool bFullyExposed = true;
		for (int32 PointIndex = 0; PointIndex < UE_ARRAY_COUNT(BodyPoints); ++PointIndex)
		{
			FHitResult BodyHit;
			GetWorld()->LineTraceSingleByChannel(BodyHit, ThreatView, BodyPoints[PointIndex], ECC_Visibility, BodyParams);
			DebugTrace(ThreatView, BodyPoints[PointIndex], BodyHit, PointLabels[PointIndex], FColor::Cyan);
			// Any structure hiding part of the body is enough; do not combine visibility across monsters.
			if (BodyHit.IsValidBlockingHit())
			{
				bFullyExposed = false;
				break;
			}
		}
		if (bFullyExposed)
		{
			OutReason = FString::Printf(TEXT("BODY FULLY EXPOSED TO %s"), *GetNameSafe(Threat));
			return false;
		}
	}

	FCollisionQueryParams PositionParams(SCENE_QUERY_STAT(TerCoverPosition), false, GetOwner());
	if (GetWorld()->OverlapBlockingTestByChannel(Location, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(GetCollisionRadius()), PositionParams))
	{
		OutReason = TEXT("BODY COLLISION");
		return false;
	}
	return true;
}

bool UTerCompanionPeekCoverComponent::FindBestPeekCover(AActor* LeaderActor,
	const TArray<AActor*>& ThreatActors, FTerCompanionPeekCoverResult& OutResult) const
{
	OutResult = FTerCompanionPeekCoverResult();
	DebugRows.Reset();
	DebugCandidateNumber = 0;
	if (!GetWorld() || !IsValid(GetOwner()) || !IsValid(LeaderActor))
	{
		return false;
	}

	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCoverSearch), false, GetOwner());
	Params.AddIgnoredActor(LeaderActor);
	Params.AddIgnoredActors(ThreatActors);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, LeaderActor->GetActorLocation(), FQuat::Identity,
		Objects, FCollisionShape::MakeSphere(SearchRadius), Params);

	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	TArray<UPrimitiveComponent*> Components;
	TSet<UPrimitiveComponent*> Seen;
	TMap<const UPrimitiveComponent*, float> Distances;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!IsValid(Component) || Seen.Contains(Component) ||
			Component->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block ||
			Component->Bounds.BoxExtent.Z * 2.0f < MinimumCoverHeight)
		{
			continue;
		}
		Seen.Add(Component);
		FVector ClosestPoint;
		const float Distance = Component->GetClosestPointOnCollision(OwnerLocation, ClosestPoint);
		Distances.Add(Component, Distance >= 0.0f ? FVector::DistSquared(OwnerLocation, ClosestPoint) :
			FVector::DistSquared(OwnerLocation, Component->Bounds.Origin));
		Components.Add(Component);
	}
	Components.Sort([&Distances](const UPrimitiveComponent& Left, const UPrimitiveComponent& Right)
	{
		return Distances.FindRef(&Left) < Distances.FindRef(&Right);
	});

	TArray<FTerCompanionPeekCoverResult> Candidates;
	for (int32 Index = 0; Index < FMath::Min(MaxCandidateComponents, Components.Num()); ++Index)
	{
		BuildCandidates(Components[Index], LeaderActor, ThreatActors, Candidates);
	}
	Candidates.Sort([OwnerLocation](const FTerCompanionPeekCoverResult& Left, const FTerCompanionPeekCoverResult& Right)
	{
		return FVector::DistSquared(OwnerLocation, Left.HideLocation) <
			FVector::DistSquared(OwnerLocation, Right.HideLocation);
	});
	for (FTerCompanionPeekCoverResult& Candidate : Candidates)
	{
		if (BuildMoveRoute(Candidate))
		{
			Candidate.bFoundCover = true;
			OutResult = Candidate;
			DebugLabel(Candidate.HideLocation, TEXT("SELECTED: nearest to Suget"), FColor::Green);
			DebugReport(FString::Printf(TEXT("SELECTED %s %s"), *GetNameSafe(Candidate.CoverActor),
				*Candidate.HideLocation.ToCompactString()));
			return true;
		}
		DebugLabel(Candidate.HideLocation, TEXT("REJECT: NO ROUTE"), FColor::Red);
	}
	DebugReport(TEXT("NO COVER -> FLEE"));
	return false;
}

void UTerCompanionPeekCoverComponent::BuildCandidates(UPrimitiveComponent* Component,
	AActor* LeaderActor, const TArray<AActor*>& ThreatActors, TArray<FTerCompanionPeekCoverResult>& OutCandidates) const
{
	const FBoxSphereBounds LocalBounds = Component->GetLocalBounds();
	const FTransform Transform = Component->GetComponentTransform();
	FTerCompanionPeekCoverResult Base;
	Base.CoverActor = Component->GetOwner();
	Base.CoverComponent = Component;
	Base.CoverTransform = Transform;
	Base.CoverCenter = Transform.TransformPosition(LocalBounds.Origin);
	Base.AxisX = Transform.TransformVectorNoScale(FVector::ForwardVector).GetSafeNormal2D();
	Base.AxisY = FVector(-Base.AxisX.Y, Base.AxisX.X, 0.0f);
	if (Base.AxisX.IsNearlyZero())
	{
		return;
	}
	// Project transformed corners: yaw, scale and a tilted structure's footprint are represented.
	for (int32 X : { -1, 1 })
	{
		for (int32 Y : { -1, 1 })
		{
			for (int32 Z : { -1, 1 })
			{
				const FVector Corner = Transform.TransformPosition(LocalBounds.Origin +
					LocalBounds.BoxExtent * FVector(X, Y, Z)) - Base.CoverCenter;
				Base.HalfExtent.X = FMath::Max(Base.HalfExtent.X, FMath::Abs(FVector::DotProduct(Corner, Base.AxisX)));
				Base.HalfExtent.Y = FMath::Max(Base.HalfExtent.Y, FMath::Abs(FVector::DotProduct(Corner, Base.AxisY)));
			}
		}
	}
	const float Radius = GetBodyRadius();
	const float Clearance = GetCollisionRadius() + CoverSurfaceGap + ArrivalTolerance;
	const float OwnerZ = GetOwner()->GetActorLocation().Z;
	const float CoverTop = Component->Bounds.Origin.Z + Component->Bounds.BoxExtent.Z;
	const float CoverBottom = Component->Bounds.Origin.Z - Component->Bounds.BoxExtent.Z;
	const FVector ToPlayer = LeaderActor->GetActorLocation() - Base.CoverCenter;
	const FString ComponentName = GetNameSafe(Component->GetOwner()) + TEXT("/") + Component->GetName();
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		DrawDebugBox(GetWorld(), Base.CoverCenter, LocalBounds.BoxExtent * Transform.GetScale3D().GetAbs(),
			Transform.GetRotation(), FColor::Yellow, false, TerCompanionCoverPrivate::DebugDuration);
	}
#endif

	const auto AddCandidate = [this, LeaderActor, &ThreatActors, &OutCandidates, &ComponentName]
		(FTerCompanionPeekCoverResult Candidate)
	{
		for (const FTerCompanionPeekCoverResult& Existing : OutCandidates)
		{
			if (Existing.CoverComponent == Candidate.CoverComponent &&
				FVector::DistSquared(Existing.HideLocation, Candidate.HideLocation) < 4.0f)
			{
				return;
			}
		}
		FString Reason;
		const bool bValid = IsCoverValid(Candidate, LeaderActor, ThreatActors, false, Reason);
		const FString Row = FString::Printf(TEXT("P%d %s %s"), ++DebugCandidateNumber, *ComponentName, *Reason);
		DebugRows.Add(Row);
		DebugLabel(Candidate.HideLocation, Row, bValid ? FColor::Green : FColor::Red);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
		if (bDebugEnabled)
		{
			DrawDebugSphere(GetWorld(), Candidate.HideLocation, GetCollisionRadius(), 12,
				bValid ? FColor::Green : FColor::Red, false, TerCompanionCoverPrivate::DebugDuration);
			DrawDebugPoint(GetWorld(), Candidate.HideLocation, 10.0f,
				FColor::Cyan, false, TerCompanionCoverPrivate::DebugDuration);
			DrawDebugPoint(GetWorld(), Candidate.HideLocation, 10.0f,
				FColor::Magenta, false, TerCompanionCoverPrivate::DebugDuration);
		}
#endif
		if (bValid)
		{
			OutCandidates.Add(Candidate);
		}
	};

	// Both rear faces are considered, with left/right silhouette edges on each.
	for (int32 Face = 0; Face < 2; ++Face)
	{
		const FVector Axis = Face == 0 ? Base.AxisX : Base.AxisY;
		const FVector Tangent = Face == 0 ? Base.AxisY : Base.AxisX;
		const float NormalExtent = Face == 0 ? Base.HalfExtent.X : Base.HalfExtent.Y;
		const float TangentExtent = Face == 0 ? Base.HalfExtent.Y : Base.HalfExtent.X;
		const FVector Outward = Axis * (FVector::DotProduct(ToPlayer, Axis) >= 0.0f ? -1.0f : 1.0f);
		FVector FaceCenter = Base.CoverCenter + Outward * (NormalExtent + Clearance);
		FaceCenter.Z = OwnerZ;

		if (CoverTop >= OwnerZ + Radius && CoverBottom <= OwnerZ - Radius)
		{
			for (float Side : { -1.0f, 1.0f })
			{
				const FVector SideDirection = Tangent * Side;
				const float PeekMargin = ArrivalTolerance + 1.0f;
				const auto MakeCandidate = [this, &Base, &FaceCenter, &SideDirection, &Outward, Radius, LeaderActor](float Offset)
				{
					FTerCompanionPeekCoverResult Candidate = Base;
					Candidate.HideLocation = FaceCenter + SideDirection * Offset;
					Candidate.BodyOffset = -Outward * Radius * 0.55f - SideDirection * Radius * 0.4f;
					const FVector FacingPlayer = (GetObservationTarget(LeaderActor) - Candidate.HideLocation).GetSafeNormal2D();
					const FVector PlayerRight(-FacingPlayer.Y, FacingPlayer.X, 0.0f);
					Candidate.PeekDirection = FVector::DotProduct(SideDirection, PlayerRight) < 0.0f
						? ETerCompanionPeekDirection::Left : ETerCompanionPeekDirection::Right;
					Candidate.PeekOffset = GetPeekOffset(Candidate, LeaderActor, Candidate.HideLocation);
					return Candidate;
				};
				const auto CanSeePlayer = [this, &MakeCandidate, LeaderActor, &ThreatActors](float Offset)
				{
					const FTerCompanionPeekCoverResult Candidate = MakeCandidate(Offset);
					return IsPlayerVisible(Candidate.HideLocation, LeaderActor, ThreatActors);
				};
				const float MaximumOffset = TangentExtent + Clearance + Radius;
				// Find the first player-visible point across this edge, then refine to hug its silhouette.
				float PreviousOffset = 0.0f;
				bool bPreviousVisible = CanSeePlayer(0.0f);
				for (int32 Sample = 1; Sample <= 4; ++Sample)
				{
					const float Offset = MaximumOffset * Sample / 4.0f;
					const bool bVisible = CanSeePlayer(Offset);
					if (bVisible)
					{
						float Low = PreviousOffset;
						float High = Offset;
						if (!bPreviousVisible)
						{
							for (int32 Iteration = 0; Iteration < 7; ++Iteration)
							{
								const float Middle = (Low + High) * 0.5f;
								if (CanSeePlayer(Middle))
								{
									High = Middle;
								}
								else
								{
									Low = Middle;
								}
							}
						}
						else
						{
							High = PreviousOffset;
						}
						AddCandidate(MakeCandidate(High + PeekMargin));
						// Also test the position in this visible interval closest to the companion.
						const float NearestOffset = FMath::Clamp(static_cast<float>(FVector::DotProduct(
							GetOwner()->GetActorLocation() - FaceCenter, SideDirection)), High + PeekMargin,
							FMath::Max(High + PeekMargin, Offset));
						if (NearestOffset > High + PeekMargin + 1.0f)
						{
							AddCandidate(MakeCandidate(NearestOffset));
						}
					}
					PreviousOffset = Offset;
					bPreviousVisible = bVisible;
				}
			}
		}
		else
		{
			DebugLabel(FaceCenter, TEXT("SIDE SKIP: cover below body height"), FColor::Yellow);
		}

		// Low objects retain the above-peek presentation.
		if (CoverTop < OwnerZ + Radius && CoverTop > OwnerZ - MaximumVerticalOffset)
		{
			FTerCompanionPeekCoverResult Candidate = Base;
			Candidate.HideLocation = FaceCenter;
			Candidate.HideLocation.Z = CoverTop;
			Candidate.BodyOffset = -Outward * Radius * 0.5f - FVector::UpVector * Radius * 0.6f;
			Candidate.PeekOffset = FVector::UpVector * Radius * 0.8f;
			Candidate.PeekDirection = ETerCompanionPeekDirection::Above;
			AddCandidate(Candidate);
		}
	}
}

bool UTerCompanionPeekCoverComponent::IsMoveSegmentClear(const FVector& Start, const FVector& End) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCoverRoute), false, GetOwner());
	FHitResult Hit;
	const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(GetCollisionRadius()), Params);
	DebugTrace(Start, End, Hit, TEXT("MOVE SWEEP"), bBlocked ? FColor::Red : FColor::Orange);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		const FVector Delta = End - Start;
		const FQuat Rotation = Delta.IsNearlyZero() ? FQuat::Identity :
			FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());
		DrawDebugCapsule(GetWorld(), (Start + End) * 0.5f, Delta.Size() * 0.5f + GetCollisionRadius(),
			GetCollisionRadius(), Rotation, bBlocked ? FColor::Red : FColor::Orange, false, TerCompanionCoverPrivate::DebugDuration);
	}
#endif
	return !bBlocked;
}

bool UTerCompanionPeekCoverComponent::BuildMoveRoute(FTerCompanionPeekCoverResult& Candidate) const
{
	const FVector Start = GetOwner()->GetActorLocation();
	if (IsMoveSegmentClear(Start, Candidate.HideLocation))
	{
		Candidate.MoveWaypoints = { Candidate.HideLocation };
		return true;
	}

	// Six-node visibility graph: start, goal, and four collision-expanded corners.
	TArray<FVector> Nodes = { Start, Candidate.HideLocation };
	const float Clearance = GetCollisionRadius() + CoverSurfaceGap + 15.0f;
	for (int32 X : { -1, 1 })
	{
		for (int32 Y : { -1, 1 })
		{
			FVector Corner = Candidate.CoverCenter +
				Candidate.AxisX * X * (Candidate.HalfExtent.X + Clearance) +
				Candidate.AxisY * Y * (Candidate.HalfExtent.Y + Clearance);
			Corner.Z = Candidate.HideLocation.Z;
			Nodes.Add(Corner);
		}
	}
	float Edges[6][6];
	for (int32 A = 0; A < 6; ++A)
	{
		Edges[A][A] = 0.0f;
		for (int32 B = A + 1; B < 6; ++B)
		{
			Edges[A][B] = Edges[B][A] = IsMoveSegmentClear(Nodes[A], Nodes[B])
				? FVector::Dist(Nodes[A], Nodes[B]) : BIG_NUMBER;
		}
	}
	float Distances[6] = { 0.0f, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER, BIG_NUMBER };
	int32 Previous[6] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	bool Visited[6] = {};
	for (int32 Step = 0; Step < 6; ++Step)
	{
		int32 Nearest = INDEX_NONE;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			if (!Visited[Index] && Distances[Index] < BIG_NUMBER &&
				(Nearest == INDEX_NONE || Distances[Index] < Distances[Nearest]))
			{
				Nearest = Index;
			}
		}
		if (Nearest == INDEX_NONE)
		{
			return false;
		}
		if (Nearest == 1)
		{
			TArray<FVector> Reversed;
			for (int32 Index = 1; Index != 0; Index = Previous[Index])
			{
				Reversed.Add(Nodes[Index]);
			}
			Candidate.MoveWaypoints.Reset();
			for (int32 Index = Reversed.Num() - 1; Index >= 0; --Index)
			{
				Candidate.MoveWaypoints.Add(Reversed[Index]);
			}
			return true;
		}
		Visited[Nearest] = true;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const float Distance = Distances[Nearest] + Edges[Nearest][Index];
			if (!Visited[Index] && Distance < Distances[Index])
			{
				Distances[Index] = Distance;
				Previous[Index] = Nearest;
			}
		}
	}
	return false;
}

void UTerCompanionPeekCoverComponent::DebugLabel(const FVector& Location, const FString& Text, const FColor& Color) const
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		DrawDebugString(GetWorld(), Location + FVector::UpVector * 40.0f, Text, nullptr, Color, TerCompanionCoverPrivate::DebugDuration, true);
		UE_LOG(LogTerCompanionCover, Log, TEXT("%s at %s"), *Text, *Location.ToCompactString());
	}
#endif
}

void UTerCompanionPeekCoverComponent::DebugTrace(const FVector& Start, const FVector& End,
	const FHitResult& Hit, const FString& Label, const FColor& Color) const
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		DrawDebugLine(GetWorld(), Start, End, Color, false, TerCompanionCoverPrivate::DebugDuration);
		if (Hit.bBlockingHit)
		{
			DrawDebugPoint(GetWorld(), Hit.ImpactPoint, 8.0f, FColor::Red, false, TerCompanionCoverPrivate::DebugDuration);
		}
		UE_LOG(LogTerCompanionCover, Log, TEXT("%s start=%s end=%s blocker=%s/%s"), *Label,
			*Start.ToCompactString(), *End.ToCompactString(), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()));
	}
#endif
}

void UTerCompanionPeekCoverComponent::DebugReport(const FString& Result) const
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		FString Text = FString::Printf(TEXT("[Suget Cover] %s | Search=%.0f MaxPlayerDistance=%.0f\n"),
			*Result, SearchRadius, MaximumLeaderDistance);
		// Keep the screenshot overlay bounded; all candidate details remain in Output Log.
		for (int32 Index = 0; Index < FMath::Min(DebugRows.Num(), 8); ++Index)
		{
			Text += DebugRows[Index] + TEXT("\n");
		}
		if (DebugRows.Num() > 8)
		{
			Text += FString::Printf(TEXT("... %d more candidates in LogTerCompanionCover"), DebugRows.Num() - 8);
		}
		UE_LOG(LogTerCompanionCover, Log, TEXT("%s"), *Text);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 1.1f, FColor::White, Text, false);
		}
	}
#endif
}
