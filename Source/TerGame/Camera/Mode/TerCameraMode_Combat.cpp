#include "Camera/Mode/TerCameraMode_Combat.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraFraming.h"
#include "Engine/Engine.h"
#include "Engine/Canvas.h"
#include "DrawDebugHelpers.h"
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

UTerCameraMode_Combat::FTargetEvaluation UTerCameraMode_Combat::EvaluateTarget(
	AActor* Target, const FVector& Point, const FVector& PlayerPivot)
{
	FTargetEvaluation Result;
	Result.Actor = Target;
	Result.Point = Point;
	const float IgnoreDistance = FMath::Max(0.0f, FramingSearchRadius);
	const float Distance = static_cast<float>(FVector::Distance(FramingPoints[0], Point));
	Result.DistanceWeight = IgnoreDistance > 0.0f ? FMath::Clamp(1.0f - Distance / IgnoreDistance, 0.0f, 1.0f) : 0.0f;
	// Follow the corrected screen direction while excluding centroid feedback from ranking.
	const FVector CameraLocation = PlayerPivot - TargetEvaluationRotation.Vector() * FMath::Max(0.0f, FrameBaseArmLength)
		+ TargetEvaluationRotation.RotateVector(FVector(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset));
	const FVector Local = TargetEvaluationRotation.UnrotateVector(Point - CameraLocation);
	if (Local.X > UE_SMALL_NUMBER && TanHalfFOV.X > UE_SMALL_NUMBER && TanHalfFOV.Y > UE_SMALL_NUMBER)
	{
		const double ScreenX = FMath::Abs(Local.Y) / (Local.X * TanHalfFOV.X);
		const double ScreenY = FMath::Abs(Local.Z) / (Local.X * TanHalfFOV.Y);
		Result.AngleWeight = ScreenY <= 1.0 ? static_cast<float>(FMath::Clamp(1.0 - ScreenX, 0.0, 1.0)) : 0.0f;
	}
	const float AngleRatio = FMath::Clamp(TargetAngleWeightRatio, 0.0f, 1.0f);
	Result.Score = (1.0f - AngleRatio) * Result.DistanceWeight + AngleRatio * Result.AngleWeight;

	const bool bWasPriority = PriorityTargets.Contains(Target);
	const float Radius = FMath::Min(IgnoreDistance, FMath::Max(0.0f, PriorityRadius)
		+ (bWasPriority ? FMath::Max(0.0f, PriorityRadiusExitMargin) : 0.0f));
	const float HalfAngle = FMath::Clamp(PriorityHalfAngle
		+ (bWasPriority ? FMath::Max(0.0f, PriorityAngleExitMargin) : 0.0f), 0.0f, 180.0f);
	const FVector Delta = Point - FramingPoints[0];
	const FVector Direction = Delta.GetSafeNormal2D();
	const FVector Forward = FRotator(0.0f, TargetEvaluationRotation.Yaw, 0.0f).Vector();
	Result.bPriority = PriorityRadius > 0.0f && Delta.SizeSquared2D() <= FMath::Square(Radius)
		&& (Direction.IsNearlyZero() || FVector::DotProduct(Direction, Forward) >= FMath::Cos(FMath::DegreesToRadians(HalfAngle)));
	if (Result.bPriority) { PriorityTargets.Add(Target); }
	else { PriorityTargets.Remove(Target); }
	return Result;
}

void UTerCameraMode_Combat::UpdateFramingTargets(const FVector& PlayerPivot)
{
	AActor* Player = GetTargetActor();
	const UTerLockOnComponent* LockOn = Player ? Player->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	FramingPoints.Reset();
	FramingPointActors.Reset();
	FramingPointWeights.Reset();
	TargetEvaluations.Reset();
	FramingPoints.Add(GetPivotLocation());
	FramingPointActors.Add(Player);
	FramingPointWeights.Add(FMath::Max(0.01f, PlayerFramingWeight));
	if (!LockOn || !GetWorld())
	{
		CandidateTargets.Reset();
		PriorityTargets.Reset();
		bHadLockOnTarget = false;
		return;
	}

	const float IgnoreDistance = FMath::Max(0.0f, FramingSearchRadius);
	const float RadiusSquared = FMath::Square(IgnoreDistance);
	FVector TargetPoint;
	const bool bHasLockOn = LockOn->GetLockOnTargetLocation(TargetPoint);
	if (bHasLockOn)
	{
		CandidateTargets.Reset();
		CandidateTargets.Add(LockOn->GetLockOnTarget());
	}
	else
	{
		const double Now = GetWorld()->GetRealTimeSeconds();
		if (bHadLockOnTarget || Now >= NextTargetQueryTime)
		{
			CandidateTargets.Reset();
			for (TActorIterator<APawn> It(GetWorld()); It; ++It)
			{
				if (*It != Player && LockOn->TryGetFramingTargetLocation(*It, TargetPoint)
					&& FVector::DistSquared(FramingPoints[0], TargetPoint) < RadiusSquared)
				{
					CandidateTargets.Add(*It);
				}
			}
			NextTargetQueryTime = Now + FMath::Max(0.0f, TargetQueryInterval);
		}
	}
	bHadLockOnTarget = bHasLockOn;
	TSet<TWeakObjectPtr<AActor>, DefaultKeyFuncs<TWeakObjectPtr<AActor>>, TInlineSetAllocator<8>> ValidCandidates;
	ValidCandidates.Reserve(CandidateTargets.Num());
	for (int32 Index = 0; Index < CandidateTargets.Num();)
	{
		AActor* Target = CandidateTargets[Index].Get();
		if (Target && (bHasLockOn ? LockOn->GetLockOnTargetLocation(TargetPoint) : LockOn->TryGetFramingTargetLocation(Target, TargetPoint))
			&& FVector::DistSquared(FramingPoints[0], TargetPoint) < RadiusSquared)
		{
			TargetEvaluations.Add(EvaluateTarget(Target, TargetPoint, PlayerPivot));
			ValidCandidates.Add(Target);
			++Index;
		}
		else
		{
			CandidateTargets.RemoveAt(Index);
		}
	}
	for (auto It = PriorityTargets.CreateIterator(); It; ++It)
	{
		if (!It->IsValid() || !ValidCandidates.Contains(*It))
		{
			It.RemoveCurrent();
		}
	}
	const auto IsBetterTarget = [](const FTargetEvaluation& A, const FTargetEvaluation& B)
	{
		if (A.bPriority != B.bPriority)
		{
			return A.bPriority;
		}
		return A.Score == B.Score ? A.Actor->GetUniqueID() < B.Actor->GetUniqueID() : A.Score > B.Score;
	};
	const int32 TargetCount = FMath::Min(TargetEvaluations.Num(), bHasLockOn ? 1 : FMath::Max(1, MaxFramingTargets));
	// Pop only the selected prefix in the same priority/score/ID order as the former full sort.
	TargetEvaluations.Heapify(IsBetterTarget);
	TArray<FTargetEvaluation, TInlineAllocator<8>> SelectedTargets;
	SelectedTargets.Reserve(TargetCount);
	for (int32 Index = 0; Index < TargetCount; ++Index)
	{
		FTargetEvaluation& Selected = SelectedTargets.AddDefaulted_GetRef();
		TargetEvaluations.HeapPop(Selected, IsBetterTarget, EAllowShrinking::No);
	}
	if (!SelectedTargets.IsEmpty())
	{
		TargetEvaluations.Insert(SelectedTargets.GetData(), SelectedTargets.Num(), 0);
	}
	for (int32 Index = 0; Index < TargetCount; ++Index)
	{
		FTargetEvaluation& Target = TargetEvaluations[Index];
		Target.bSelected = true;
		FramingPoints.Add(Target.Point);
		FramingPointActors.Add(Target.Actor);
		FramingPointWeights.Add(Target.DistanceWeight);
	}
}

float UTerCameraMode_Combat::GetCentroidOffsetLimit(const FVector& PlayerPivot) const
{
	const float RatioLimit = FrameBaseArmLength * FMath::Clamp(MaxCentroidOffsetRatio, 0.0f, 0.9f);
	// Keep the player beyond the near plane even with profile height, pivot lag, or a changing view direction.
	const float PlayerPivotDistance = static_cast<float>(FVector::Distance(PlayerPivot, FramingPoints[0]));
	const float DepthClearance = FMath::Max(FMath::Max(10.0f, GNearClippingPlane), FMath::Max(0.0f, MinPlayerCameraDistance));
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
		if (!It.Key().IsValid() || !CandidateTargets.Contains(It.Key())) { It.RemoveCurrent(); }
		else if (!FramingPointActors.Contains(It.Key())) { It.Value() = -1.0; }
	}
	FramingPoints.SetNum(1, EAllowShrinking::No);
	FramingPointActors.SetNum(1, EAllowShrinking::No);
	FramingPointWeights.SetNum(1, EAllowShrinking::No);
	const float OffsetLimit = GetCentroidOffsetLimit(PlayerPivot);
	FVector AcceptedPreviewOffset = PreviewCentroidOffset(FVector::ZeroVector, DeltaTime).GetClampedToMaxSize(OffsetLimit);
	const FRotator ScreenRotation = GetPivotRotation();
	for (const FTargetEvaluation& Candidate : TargetEvaluations)
	{
		if (!Candidate.bSelected) { continue; }
		FramingPoints.Add(Candidate.Point);
		FramingPointActors.Add(Candidate.Actor);
		FramingPointWeights.Add(Candidate.DistanceWeight);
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
		CandidateTargets.Reset();
		PriorityTargets.Reset();
		RejectedFramingTargets.Reset();
		NextTargetQueryTime = 0.0;
		bHadLockOnTarget = false;
		CurrentCentroidOffset = FVector::ZeroVector;
	}
	UpdateManualRotation();
	TargetEvaluationRotation = ManualRotation + FRotator(CurrentRotationCorrection.Y, CurrentRotationCorrection.X, 0.0f);
	TargetEvaluationRotation.Pitch = FMath::ClampAngle(TargetEvaluationRotation.Pitch, ViewPitchMin, ViewPitchMax);
	TargetEvaluationRotation.Normalize();
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	const bool bProjectionValid = FTerCameraFraming::ComputeProjection(
		GetTerCameraComponent(), Controller, CurrentProfile.FieldOfView, TanHalfFOV);
	UpdateFramingTargets(PlayerPivot);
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
#if !UE_BUILD_SHIPPING
	if (bDrawFramingDebug)
	{
		DebugPlayerPivot = PlayerPivot;
		DebugDesiredCentroid = PlayerPivot + ComputeCentroidOffset(PlayerPivot);
	}
#endif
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
	const float PitchLimit = FMath::Clamp(MaxFramingPitch, 0.0f, 90.0f);
	Context.ViewPitchMin = FMath::Max(ViewPitchMin, ManualRotation.Pitch - PitchLimit);
	Context.ViewPitchMax = FMath::Min(ViewPitchMax, ManualRotation.Pitch + PitchLimit);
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
#if !UE_BUILD_SHIPPING
	if (bDrawFramingDebug)
	{
		DebugCandidateCameraLocation = PivotLocation - ViewRotation.Vector() * FMath::Max(0.0f, BaseArmLength + CurrentExtraDistance)
			+ ViewRotation.RotateVector(Context.Offset);
	}
#endif
	return BaseArmLength + CurrentExtraDistance;
}

void UTerCameraMode_Combat::DrawDebug(UCanvas* Canvas) const
{
	Super::DrawDebug(Canvas);
#if !UE_BUILD_SHIPPING
	if (!bDrawFramingDebug || !Canvas || !GEngine || Canvas->ClipX <= 0.0f || Canvas->ClipY <= 0.0f || FramingPoints.IsEmpty())
	{
		return;
	}
	FVector2D ContentSize(Canvas->ClipX, Canvas->ClipY);
	const UTerCameraComponent* Camera = GetTerCameraComponent();
	if (Camera->bConstrainAspectRatio && Camera->AspectRatio > UE_SMALL_NUMBER)
	{
		ContentSize.X = FMath::Min(ContentSize.X, ContentSize.Y * Camera->AspectRatio);
		ContentSize.Y = ContentSize.X / Camera->AspectRatio;
	}
	const FVector2D ContentOrigin = (FVector2D(Canvas->ClipX, Canvas->ClipY) - ContentSize) * 0.5;
	const FVector2D Margin(FMath::Clamp(SafeAreaMargin.X, 0.0, 0.45), FMath::Clamp(SafeAreaMargin.Y, 0.0, 0.45));
	const FVector2D SafeMin = ContentOrigin + ContentSize * Margin;
	const FVector2D SafeMax = ContentOrigin + ContentSize * (FVector2D::UnitVector - Margin);
	Canvas->K2_DrawBox(SafeMin, SafeMax - SafeMin, 2.0f, FLinearColor::Green);
	auto DrawMarker = [&](const FVector& Point, const FString& Label, FColor Color, int32 Index)
	{
		const FVector Rendered = Canvas->Project(Point);
		const bool bBehind = Rendered.Z <= 0.0;
		const FVector2D Position = bBehind ? FVector2D(24.0, 60.0 + Index * 28.0)
			: FVector2D(FMath::Clamp(Rendered.X, 12.0, FMath::Max(12.0, Canvas->ClipX - 12.0)),
				FMath::Clamp(Rendered.Y, 12.0, FMath::Max(12.0, Canvas->ClipY - 12.0)));
		const bool bInside = !bBehind && Rendered.X >= SafeMin.X && Rendered.X <= SafeMax.X
			&& Rendered.Y >= SafeMin.Y && Rendered.Y <= SafeMax.Y;
		Canvas->K2_DrawLine(Position - FVector2D(6.0, 0.0), Position + FVector2D(6.0, 0.0), 2.0f, FLinearColor(Color));
		Canvas->K2_DrawLine(Position - FVector2D(0.0, 6.0), Position + FVector2D(0.0, 6.0), 2.0f, FLinearColor(Color));
		Canvas->SetDrawColor(Color);
		const FVector2D TextPosition(FMath::Clamp(Position.X + 9.0, 0.0, FMath::Max(0.0, Canvas->ClipX - 350.0)),
			FMath::Clamp(Position.Y + 6.0, 0.0, FMath::Max(0.0, Canvas->ClipY - 20.0)));
		Canvas->DrawText(GEngine->GetSmallFont(), Label + (bBehind ? TEXT(" BEHIND") : (bInside ? TEXT(" IN") : TEXT(" OUT/EDGE"))),
			TextPosition.X, TextPosition.Y);
	};
	DrawMarker(FramingPoints[0], TEXT("P player"), FColor::Cyan, 0);
	for (int32 Index = 0; Index < TargetEvaluations.Num(); ++Index)
	{
		const FTargetEvaluation& Target = TargetEvaluations[Index];
		const bool bFramed = FramingPointActors.Contains(Target.Actor) && bFramingValid;
		const double* EligibleSince = RejectedFramingTargets.Find(Target.Actor);
		const bool bWaiting = Target.bSelected && EligibleSince && *EligibleSince >= 0.0;
		const TCHAR* State = bFramed ? TEXT("FRAMED") : (bWaiting ? TEXT("WAIT") : (Target.bSelected ? TEXT("REJECTED") : TEXT("N-LIMIT")));
		const FColor Color = bFramed ? (Target.bPriority ? FColor::Yellow : FColor::Green)
			: (bWaiting ? FColor::Orange : (Target.bSelected ? FColor::Red : FColor(150, 150, 150)));
		DrawMarker(Target.Point, FString::Printf(TEXT("%s %s%s d=%.2f a=%.2f s=%.2f"),
			*GetNameSafe(Target.Actor.Get()), Target.bPriority ? TEXT("PRIORITY ") : TEXT(""), State,
			Target.DistanceWeight, Target.AngleWeight, Target.Score), Color, Index + 1);
	}
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	const FVector ActualCamera = Controller && Controller->PlayerCameraManager
		? Controller->PlayerCameraManager->GetCameraLocation() : View.Location;
	const double ActualDistance = FVector::Distance(ActualCamera, FramingPoints[0]);
	const double SolverDistance = FVector::Distance(DebugCandidateCameraLocation, FramingPoints[0]);
	Canvas->SetDrawColor(FColor::White);
	Canvas->DrawText(GEngine->GetSmallFont(), TEXT("Combat: cyan P | green framed | yellow priority/framed | red rejected | orange wait | gray N-limit. Cross=Canvas view"),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 80.0f));
	Canvas->DrawText(GEngine->GetSmallFont(), FString::Printf(
		TEXT("Player camera distance: actual %.1f / solver %.1f / minimum %.1f cm | base arm %.1f | extra %.1f"),
		ActualDistance, SolverDistance, MinPlayerCameraDistance, FrameBaseArmLength, CurrentExtraDistance),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 60.0f));
	Canvas->SetDrawColor(ActualDistance < FMath::Max(0.0f, MinPlayerCameraDistance) ? FColor::Red : FColor::White);
	Canvas->DrawText(GEngine->GetSmallFont(), TEXT("Minimum constrains centroid before collision/blend. A short base arm or wall collision can violate it. d/a/s = distance/angle/score"),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 40.0f));

	UWorld* World = GetWorld();
	if (!World) { return; }
	const FVector Centroid = DebugPlayerPivot + CurrentCentroidOffset;
	DrawDebugSphere(World, Centroid, 12.0f, 12, FColor::Cyan, false, 0.0f);
	DrawDebugSphere(World, DebugDesiredCentroid, 16.0f, 12, FColor::Magenta, false, 0.0f);
	DrawDebugLine(World, Centroid, DebugDesiredCentroid, FColor::Magenta, false, 0.0f);
	// Match the direction used for target evaluation, horizontally at the player's feet.
	FVector GroundOrigin = GetTargetActor() ? GetTargetActor()->GetActorLocation() : FramingPoints[0];
	if (GetTargetActor())
	{
		FVector BoundsOrigin;
		FVector BoundsExtent;
		GetTargetActor()->GetActorBounds(true, BoundsOrigin, BoundsExtent);
		GroundOrigin.Z = BoundsOrigin.Z - BoundsExtent.Z;
	}
	const float IgnoreRadius = FMath::Max(0.0f, FramingSearchRadius);
	auto DrawArc = [&](float Radius, float HalfAngle, FColor Color, bool bSector)
	{
		constexpr int32 Segments = 64;
		FVector First = GroundOrigin;
		FVector Previous = GroundOrigin;
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Yaw = TargetEvaluationRotation.Yaw - HalfAngle + 2.0f * HalfAngle * Index / Segments;
			const FVector Point = GroundOrigin + FRotator(0.0f, Yaw, 0.0f).Vector() * Radius;
			if (Index == 0) { First = Point; }
			else { DrawDebugLine(World, Previous, Point, Color, false, 0.0f); }
			Previous = Point;
		}
		if (bSector)
		{
			DrawDebugLine(World, GroundOrigin, First, Color, false, 0.0f);
			DrawDebugLine(World, GroundOrigin, Previous, Color, false, 0.0f);
		}
	};
	DrawArc(IgnoreRadius, 180.0f, FColor(150, 150, 150), false);
	if (PriorityRadius > 0.0f)
	{
		DrawArc(FMath::Min(IgnoreRadius, FMath::Max(0.0f, PriorityRadius)), FMath::Clamp(PriorityHalfAngle, 0.0f, 180.0f), FColor::Yellow, true);
		DrawArc(FMath::Min(IgnoreRadius, FMath::Max(0.0f, PriorityRadius) + FMath::Max(0.0f, PriorityRadiusExitMargin)),
			FMath::Clamp(PriorityHalfAngle + FMath::Max(0.0f, PriorityAngleExitMargin), 0.0f, 180.0f), FColor::Orange, true);
	}
#endif
}

void UTerCameraMode_Combat::ApplySpatialTransition(const FTransform& Transform)
{
	Super::ApplySpatialTransition(Transform);
	const double Yaw = Transform.Rotator().Yaw;
	ManualRotation.Yaw = FRotator::NormalizeAxis(ManualRotation.Yaw + Yaw);
	TargetEvaluationRotation.Yaw = FRotator::NormalizeAxis(TargetEvaluationRotation.Yaw + Yaw);
	CurrentCentroidOffset = Transform.TransformVectorNoScale(CurrentCentroidOffset);
	for (FVector& Point : FramingPoints)
	{
		Point = Transform.TransformPosition(Point);
	}
	for (FTargetEvaluation& Evaluation : TargetEvaluations)
	{
		Evaluation.Point = Transform.TransformPosition(Evaluation.Point);
	}
#if !UE_BUILD_SHIPPING
	DebugDesiredCentroid = Transform.TransformPosition(DebugDesiredCentroid);
	DebugPlayerPivot = Transform.TransformPosition(DebugPlayerPivot);
	DebugCandidateCameraLocation = Transform.TransformPosition(DebugCandidateCameraLocation);
#endif
}
