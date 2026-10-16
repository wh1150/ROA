#include "Camera/Mode/TerCameraMode_Combat.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraFraming.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"

float UTerCameraMode_Combat::ComputeBaseArmLength(float DeltaTime)
{
	FrameBaseArmLength = Super::ComputeBaseArmLength(DeltaTime);
	return FrameBaseArmLength;
}

void UTerCameraMode_Combat::AbsorbRotationCorrection()
{
	ManualRotation += FRotator(CurrentRotationCorrection.Y, CurrentRotationCorrection.X, 0.0f);
	ManualRotation.Pitch = FMath::ClampAngle(ManualRotation.Pitch, ViewPitchMin, ViewPitchMax);
	ManualRotation.Roll = 0.0f;
	ManualRotation.Normalize();
	CurrentRotationCorrection = FVector2D::ZeroVector;
	DesiredRotationCorrection = FVector2D::ZeroVector;
}

void UTerCameraMode_Combat::UpdateManualRotation()
{
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	const UTerCameraModeStack* Stack = GetTerCameraComponent()->GetCameraModeStack();
	const bool bIsTop = Stack && Stack->IsTopCameraMode(this);
	const bool bResumingTop = bIsTop && !bWasTopOfStack && !bResetInterpolation;
	const FRotator ExternalDelta = GetTerCameraComponent()->GetExternalControlRotationDelta();
	const bool bExternalRotation = !FMath::IsNearlyZero(ExternalDelta.Pitch, 0.001f)
		|| !FMath::IsNearlyZero(ExternalDelta.Yaw, 0.001f);
	if (bResetInterpolation || bResumingTop)
	{
		// The controller already includes this frame's input and the previous stack blend.
		ManualRotation = GetPivotRotation();
		CurrentRotationCorrection = FVector2D::ZeroVector;
		DesiredRotationCorrection = FVector2D::ZeroVector;
		AutoCorrectionResumeTime = Now;
		if (bResetInterpolation)
		{
			CurrentExtraDistance = 0.0f;
			bFramingValid = false;
			bDistanceCorrectionActive = false;
		}
	}
	else
	{
		if (bExternalRotation) { AbsorbRotationCorrection(); }
		// Advance the manual base only for external changes or the explicit events above.
		ManualRotation += FRotator(ExternalDelta.Pitch, ExternalDelta.Yaw, 0.0f);
	}
	ManualRotation.Pitch = FMath::ClampAngle(ManualRotation.Pitch, ViewPitchMin, ViewPitchMax);
	ManualRotation.Roll = 0.0f;
	ManualRotation.Normalize();
	if (bExternalRotation) { AutoCorrectionResumeTime = Now + FMath::Max(0.0f, AutoCorrectionResumeDelay); }
	bManualOverride = bExternalRotation || bResumingTop || Now < AutoCorrectionResumeTime;
	bWasTopOfStack = bIsTop;
}

void UTerCameraMode_Combat::UpdateFramingTargets()
{
	AActor* Player = GetTargetActor();
	const UTerLockOnComponent* LockOn = Player ? Player->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	FramingPoints.Reset();
	FramingPointActors.Reset();
	FramingPointWeights.Reset();
	FramingPoints.Add(GetPivotLocation());
	FramingPointActors.Add(Player);
	FramingPointWeights.Add(FMath::Max(0.01f, PlayerFramingWeight));
	if (!LockOn || !GetWorld())
	{
		FramingTargets.Reset();
		bHadLockOnTarget = false;
		return;
	}

	const float IgnoreDistance = FMath::Max(0.0f, FramingSearchRadius);
	auto AddTarget = [&](AActor* Target, const FVector& Point)
	{
		const float Distance = static_cast<float>(FVector::Distance(FramingPoints[0], Point));
		if (IgnoreDistance > 0.0f && Distance < IgnoreDistance)
		{
			FramingPoints.Add(Point);
			FramingPointActors.Add(Target);
			FramingPointWeights.Add(1.0f - Distance / IgnoreDistance);
		}
	};
	FVector TargetPoint;
	if (LockOn->GetLockOnTargetLocation(TargetPoint))
	{
		FramingTargets.Reset();
		AddTarget(LockOn->GetLockOnTarget(), TargetPoint);
		bHadLockOnTarget = true;
		return;
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	const float RadiusSquared = FMath::Square(IgnoreDistance);
	if (bHadLockOnTarget || Now >= NextTargetQueryTime)
	{
		struct FCandidate
		{
			APawn* Pawn;
			double DistanceSquared;
		};
		TArray<FCandidate> Candidates;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (*It != Player && LockOn->TryGetFramingTargetLocation(*It, TargetPoint))
			{
				const double DistanceSquared = FVector::DistSquared(FramingPoints[0], TargetPoint);
				if (DistanceSquared < RadiusSquared) { Candidates.Add({*It, DistanceSquared}); }
			}
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			return A.DistanceSquared == B.DistanceSquared
				? A.Pawn->GetUniqueID() < B.Pawn->GetUniqueID() : A.DistanceSquared < B.DistanceSquared;
		});
		FramingTargets.Reset();
		for (int32 Index = 0; Index < FMath::Min(Candidates.Num(), FMath::Max(1, MaxFramingTargets)); ++Index)
		{
			FramingTargets.Add(Candidates[Index].Pawn);
		}
		NextTargetQueryTime = Now + FMath::Max(0.0f, TargetQueryInterval);
	}
	bHadLockOnTarget = false;
	for (int32 Index = 0; Index < FramingTargets.Num();)
	{
		AActor* Target = FramingTargets[Index].Get();
		if (Target && LockOn->TryGetFramingTargetLocation(Target, TargetPoint)
			&& FVector::DistSquared(FramingPoints[0], TargetPoint) < RadiusSquared)
		{
			AddTarget(Target, TargetPoint);
			++Index;
		}
		else
		{
			FramingTargets.RemoveAt(Index);
		}
	}
}

float UTerCameraMode_Combat::GetCentroidOffsetLimit(const FVector& PlayerPivot) const
{
	const float RatioLimit = FrameBaseArmLength * FMath::Clamp(MaxCentroidOffsetRatio, 0.0f, 0.9f);
	// Keep the player beyond the near plane even with profile height, pivot lag, or a changing view direction.
	const float PlayerPivotDistance = static_cast<float>(FVector::Distance(PlayerPivot, FramingPoints[0]));
	const float DepthClearance = FMath::Max(10.0f, GNearClippingPlane);
	const float DepthLimit = FMath::Max(0.0f, FrameBaseArmLength - PlayerPivotDistance - DepthClearance);
	return FMath::Min(RatioLimit, DepthLimit);
}

FVector UTerCameraMode_Combat::ComputeCentroidOffset(const FVector& PlayerPivot) const
{
	if (FramingPoints.Num() <= 1) { return FVector::ZeroVector; }
	FVector WeightedCenter = FVector::ZeroVector;
	double WeightSum = 0.0;
	for (int32 Index = 0; Index < FramingPoints.Num(); ++Index)
	{
		WeightedCenter += FramingPoints[Index] * FramingPointWeights[Index];
		WeightSum += FramingPointWeights[Index];
	}
	WeightedCenter /= WeightSum;
	const FVector DesiredOffset = WeightedCenter + FVector::UpVector * CurrentProfile.PivotHeightOffset - PlayerPivot;
	return DesiredOffset.GetClampedToMaxSize(GetCentroidOffsetLimit(PlayerPivot));
}

FVector UTerCameraMode_Combat::PreviewCentroidOffset(const FVector& DesiredOffset, float DeltaTime) const
{
	FVector Result;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Result[Axis] = FTerCameraFraming::InterpolateCorrection(CurrentCentroidOffset[Axis],
			DesiredOffset[Axis], DeltaTime, CentroidEntrySpeed, CentroidReturnSpeed);
	}
	return Result;
}

FVector UTerCameraMode_Combat::FilterFramingTargets(const FVector& PlayerPivot, float DeltaTime)
{
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	for (auto It = RejectedFramingTargets.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !FramingPointActors.Contains(It.Key())) { It.RemoveCurrent(); }
	}
	struct FFramingCandidate
	{
		FVector Point;
		TWeakObjectPtr<AActor> Actor;
		float Weight;
		int32 OriginalIndex;
	};
	TArray<FFramingCandidate, TInlineAllocator<8>> Candidates;
	for (int32 Index = 1; Index < FramingPoints.Num(); ++Index)
	{
		Candidates.Add({FramingPoints[Index], FramingPointActors[Index], FramingPointWeights[Index], Index});
	}
	Candidates.Sort([](const FFramingCandidate& A, const FFramingCandidate& B)
	{
		return A.Weight == B.Weight ? A.OriginalIndex < B.OriginalIndex : A.Weight > B.Weight;
	});
	FramingPoints.SetNum(1, EAllowShrinking::No);
	FramingPointActors.SetNum(1, EAllowShrinking::No);
	FramingPointWeights.SetNum(1, EAllowShrinking::No);
	const float OffsetLimit = GetCentroidOffsetLimit(PlayerPivot);
	FVector AcceptedPreviewOffset = PreviewCentroidOffset(FVector::ZeroVector, DeltaTime).GetClampedToMaxSize(OffsetLimit);
	const FRotator ScreenRotation = GetPivotRotation();
	for (const FFramingCandidate& Candidate : Candidates)
	{
		FramingPoints.Add(Candidate.Point);
		FramingPointActors.Add(Candidate.Actor);
		FramingPointWeights.Add(Candidate.Weight);
		auto DiscardCandidate = [&]()
		{
			// Only the trial point is removed; previously accepted targets remain untouched.
			const int32 AcceptedCount = FramingPoints.Num() - 1;
			FramingPoints.SetNum(AcceptedCount, EAllowShrinking::No);
			FramingPointActors.SetNum(AcceptedCount, EAllowShrinking::No);
			FramingPointWeights.SetNum(AcceptedCount, EAllowShrinking::No);
		};
		const FVector DesiredOffset = ComputeCentroidOffset(PlayerPivot);
		const FVector PreviewOffset = PreviewCentroidOffset(DesiredOffset, DeltaTime).GetClampedToMaxSize(OffsetLimit);
		const bool bReentryTrial = RejectedFramingTargets.Contains(Candidate.Actor);
		const FVector TrialOffsets[] = {PreviewOffset, DesiredOffset};
		const int32 PivotCount = PreviewOffset.Equals(DesiredOffset, UE_KINDA_SMALL_NUMBER) ? 1 : 2;
		bool bFeasible = true;
		for (int32 PivotIndex = 0; PivotIndex < PivotCount; ++PivotIndex)
		{
			FTerCameraFraming Context = MakeFramingContext(PlayerPivot + TrialOffsets[PivotIndex]);
			if (bReentryTrial)
			{
				// The tighter margin belongs only to this candidate's admission trial.
				const float ExtraMargin = FMath::Clamp(FramingReentryMargin, 0.0f, 0.1f);
				Context.SafeAreaMargin += FVector2D(ExtraMargin, ExtraMargin);
			}
			const FVector CameraLocation = Context.PivotLocation - ScreenRotation.Vector()
				* FMath::Max(0.0f, FrameBaseArmLength + CurrentExtraDistance) + ScreenRotation.RotateVector(Context.Offset);
			// Adding a target moves the centroid, so recheck depth for the entire proposed group.
			for (int32 Index = 0; Index < FramingPoints.Num(); ++Index)
			{
				if (ScreenRotation.UnrotateVector(FramingPoints[Index] - CameraLocation).X <= 0.0)
				{
					bFeasible = false;
					break;
				}
			}
			if (!bFeasible || !Context.CanFrameWithinLimits(FrameBaseArmLength, MaxFramingDistance))
			{
				bFeasible = false;
				break;
			}
		}
		if (!bFeasible)
		{
			RejectedFramingTargets.FindOrAdd(Candidate.Actor) = -1.0;
			DiscardCandidate();
			continue;
		}
		if (double* EligibleSince = RejectedFramingTargets.Find(Candidate.Actor))
		{
			if (*EligibleSince < 0.0) { *EligibleSince = Now; }
			if (Now - *EligibleSince < FMath::Max(0.0f, FramingReentryDelay))
			{
				DiscardCandidate();
				continue;
			}
		}
		RejectedFramingTargets.Remove(Candidate.Actor);
		AcceptedPreviewOffset = PreviewOffset;
	}
	return AcceptedPreviewOffset;
}

FVector UTerCameraMode_Combat::ComputeCameraPivotLocation(const FVector& PlayerPivot, float DeltaTime)
{
	if (bResetInterpolation)
	{
		FramingTargets.Reset();
		RejectedFramingTargets.Reset();
		NextTargetQueryTime = 0.0;
		bHadLockOnTarget = false;
		CurrentCentroidOffset = FVector::ZeroVector;
	}
	UpdateManualRotation();
	UpdateFramingTargets();
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	const bool bProjectionValid = FTerCameraFraming::ComputeProjection(
		GetTerCameraComponent(), Controller, CurrentProfile.FieldOfView, TanHalfFOV);
	if (bProjectionValid)
	{
		CurrentCentroidOffset = FilterFramingTargets(PlayerPivot, DeltaTime);
	}
	else
	{
		for (auto& Rejected : RejectedFramingTargets) { Rejected.Value = -1.0; }
		FramingPoints.SetNum(1);
		FramingPointActors.SetNum(1);
		FramingPointWeights.SetNum(1);
		CurrentCentroidOffset = PreviewCentroidOffset(FVector::ZeroVector, DeltaTime)
			.GetClampedToMaxSize(GetCentroidOffsetLimit(PlayerPivot));
	}
	const bool bHasFraming = bProjectionValid && FramingPoints.Num() > 1;
	if (bFramingValid && !bHasFraming) { AbsorbRotationCorrection(); }
	bFramingValid = bHasFraming;
	return PlayerPivot + CurrentCentroidOffset;
}

FTerCameraFraming UTerCameraMode_Combat::MakeFramingContext(const FVector& PivotLocation) const
{
	FTerCameraFraming Context;
	Context.Points = FramingPoints;
	Context.PivotLocation = PivotLocation;
	Context.Offset = FVector(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset);
	Context.BaseRotation = ManualRotation;
	Context.TanHalfFOV = TanHalfFOV;
	Context.SafeAreaMargin = SafeAreaMargin;
	Context.RotationLimit = FMath::Clamp(MaxFramingRotation, 0.0f, 90.0f);
	Context.ViewPitchMin = ViewPitchMin;
	Context.ViewPitchMax = ViewPitchMax;
	return Context;
}

FRotator UTerCameraMode_Combat::ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime)
{
	const FTerCameraFraming Context = MakeFramingContext(PivotLocation);
	DesiredRotationCorrection = bFramingValid ? Context.SolveRotation(BaseArmLength) : FVector2D::ZeroVector;
	if (bFramingValid && Context.GetOverflow(Context.GetRotation(DesiredRotationCorrection),
		BaseArmLength + FMath::Max(0.0f, MaxFramingDistance)) > 0.0f)
	{
		// The feasibility check may have found a different solution at the maximum arm.
		// Use that solution rather than expanding to the cap around an infeasible base-arm rotation.
		DesiredRotationCorrection = Context.SolveRotation(BaseArmLength + FMath::Max(0.0f, MaxFramingDistance));
	}
	bRotationInsufficient = bFramingValid && Context.GetOverflow(Context.GetRotation(DesiredRotationCorrection), BaseArmLength) > 0.0f;
	if (!bManualOverride)
	{
		FVector2D NextCorrection;
		NextCorrection.X = FTerCameraFraming::InterpolateCorrection(CurrentRotationCorrection.X,
			DesiredRotationCorrection.X, DeltaTime, FramingRotationEntrySpeed, FramingRotationReturnSpeed);
		NextCorrection.Y = FTerCameraFraming::InterpolateCorrection(CurrentRotationCorrection.Y,
			DesiredRotationCorrection.Y, DeltaTime, FramingRotationEntrySpeed, FramingRotationReturnSpeed);
		if (NextCorrection.Size() > Context.RotationLimit)
		{
			NextCorrection *= Context.RotationLimit / NextCorrection.Size();
		}
		const FVector2D Step = NextCorrection - CurrentRotationCorrection;
		const double MaxStep = FMath::Max(0.0f, MaxFramingViewRotationSpeed) * FMath::Max(0.0f, DeltaTime);
		if (MaxFramingViewRotationSpeed > 0.0f && Step.Size() > MaxStep)
		{
			NextCorrection = CurrentRotationCorrection + Step * (MaxStep / Step.Size());
		}
		CurrentRotationCorrection = NextCorrection;
	}
	return Context.GetRotation(CurrentRotationCorrection);
}

float UTerCameraMode_Combat::ComputeFinalArmLength(
	const FVector& PivotLocation, const FRotator& ViewRotation, float BaseArmLength, float DeltaTime)
{
	const FTerCameraFraming Context = MakeFramingContext(PivotLocation);
	const FRotator Remaining = (Context.GetRotation(DesiredRotationCorrection) - ViewRotation).GetNormalized();
	const bool bRotationReached = FVector2D(Remaining.Yaw, Remaining.Pitch).Size()
		<= FMath::Clamp(FramingDistanceRotationTolerance, 0.01f, 90.0f);
	bDistanceCorrectionActive = bFramingValid && bRotationInsufficient
		&& (bDistanceCorrectionActive || bRotationReached);
	const float DesiredDistance = bDistanceCorrectionActive
		? Context.SolveDistance(ViewRotation, BaseArmLength, MaxFramingDistance) : 0.0f;
	CurrentExtraDistance = FMath::Clamp(FTerCameraFraming::InterpolateCorrection(CurrentExtraDistance,
		DesiredDistance, DeltaTime, FramingDistanceEntrySpeed, FramingDistanceReturnSpeed),
		0.0f, FMath::Max(0.0f, MaxFramingDistance));
	return BaseArmLength + CurrentExtraDistance;
}
