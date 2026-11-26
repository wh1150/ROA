// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerCompanionPeekCoverComponent.h"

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

// --- 엄폐 탐색 및 검증 -----------------------------

bool UTerCompanionPeekCoverComponent::FindBestPeekCover(AActor* LeaderActor,
	const TArray<AActor*>& ThreatActors, FTerCompanionPeekCoverResult& OutResult) const
{
	// Preserve the existing Blueprint contract; only explicit Begin/Advance callers are budgeted per frame.
	UTerCompanionPeekCoverComponent* Self = const_cast<UTerCompanionPeekCoverComponent*>(this);
	Self->BeginSearch(LeaderActor, ThreatActors);
	while (SearchStatus == ETerCompanionCoverSearchStatus::Pending)
	{
		FSearchBudget Budget;
		Budget.Queries = Budget.Operations = MAX_int32;
		Budget.Deadline = TNumericLimits<double>::Max();
		Self->AdvanceSearch(Budget);
	}
	return GetSearchResult(OutResult);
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
			OutReason = TEXT("BODY FULLY EXPOSED");
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
			if (bDebugEnabled) OutReason = FString::Printf(TEXT("BODY FULLY EXPOSED TO %s"), *GetNameSafe(Threat));
#endif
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

// --- 충돌, 시야 및 피킹 위치 계산 -----------------------------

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
	AActor* LeaderActor, const FVector& Location, float Radius) const
{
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

// --- 디버그 시각화 -----------------------------

void UTerCompanionPeekCoverComponent::SetDebugEnabled(bool bEnabled)
{
	bDebugEnabled = bEnabled;
	if (!bEnabled) { DebugRows.Reset(); DebugCandidateNumber = 0; }
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (!bEnabled && GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
}

void UTerCompanionPeekCoverComponent::DebugLabel(const FVector& Location, const TCHAR* Text, const FColor& Color) const
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		DrawDebugString(GetWorld(), Location + FVector::UpVector * 40.0f, Text, nullptr, Color, TerCompanionCoverPrivate::DebugDuration, true);
		UE_LOG(LogTerCompanionCover, Log, TEXT("%s at %s"), Text, *Location.ToCompactString());
	}
#endif
}

void UTerCompanionPeekCoverComponent::DebugTrace(const FVector& Start, const FVector& End,
	const FHitResult& Hit, const TCHAR* Label, const FColor& Color) const
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDebugEnabled)
	{
		DrawDebugLine(GetWorld(), Start, End, Color, false, TerCompanionCoverPrivate::DebugDuration);
		if (Hit.bBlockingHit)
		{
			DrawDebugPoint(GetWorld(), Hit.ImpactPoint, 8.0f, FColor::Red, false, TerCompanionCoverPrivate::DebugDuration);
		}
		UE_LOG(LogTerCompanionCover, Log, TEXT("%s start=%s end=%s blocker=%s/%s"), Label,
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
