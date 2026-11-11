#include "Camera/Mode/TerCameraMode_LockOn.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraFraming.h"
#include "Camera/TerCameraTags.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"

namespace TerCameraMode_LockOnPrivate
{
	constexpr float RotationTolerance = 0.01f;

	void DrawFramingMarker(UCanvas* Canvas, FVector2D Position, const FString& Label, FColor Color, bool bSolver)
	{
		const bool bClipped = Position.X < 8.0 || Position.X > Canvas->ClipX - 8.0
			|| Position.Y < 8.0 || Position.Y > Canvas->ClipY - 8.0;
		Position.X = FMath::Clamp(Position.X, 8.0, FMath::Max(8.0, static_cast<double>(Canvas->ClipX) - 8.0));
		Position.Y = FMath::Clamp(Position.Y, 8.0, FMath::Max(8.0, static_cast<double>(Canvas->ClipY) - 8.0));
		if (bSolver)
		{
			Canvas->K2_DrawBox(Position - FVector2D(6.0, 6.0), FVector2D(12.0, 12.0), 2.0f, FLinearColor(Color));
		}
		else
		{
			Canvas->K2_DrawLine(Position - FVector2D(9.0, 0.0), Position + FVector2D(9.0, 0.0), 2.0f, FLinearColor(Color));
			Canvas->K2_DrawLine(Position - FVector2D(0.0, 9.0), Position + FVector2D(0.0, 9.0), 2.0f, FLinearColor(Color));
		}
		Canvas->SetDrawColor(Color);
		Canvas->DrawText(GEngine->GetSmallFont(), Label + (bClipped ? TEXT(" [edge]") : TEXT("")),
			FMath::Clamp(static_cast<float>(Position.X) + 10.0f, 4.0f, FMath::Max(4.0f, Canvas->ClipX - 180.0f)),
			FMath::Clamp(static_cast<float>(Position.Y) + (bSolver ? -20.0f : 12.0f), 4.0f, FMath::Max(4.0f, Canvas->ClipY - 20.0f)));
	}
}

UTerCameraMode_LockOn::UTerCameraMode_LockOn()
{
	AcceptedEffectTypes.RemoveTag(TerCameraTags::EffectType_Align);

	BlendTime = 0.3f;
}

UTerLockOnComponent* UTerCameraMode_LockOn::GetLockOnComponent() const
{
	if (!CachedLockOnComponent.IsValid())
	{
		if (const AActor* TargetActor = GetTargetActor())
		{
			CachedLockOnComponent = TargetActor->FindComponentByClass<UTerLockOnComponent>();
		}
	}

	return CachedLockOnComponent.Get();
}

FRotator UTerCameraMode_LockOn::ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime)
{
	if (bResetInterpolation)
	{
		ResetFraming();
		SmoothedLookAtRotation = GetPivotRotation();
		PreviousFramingViewRotation = SmoothedLookAtRotation;
		PreviousFramingViewRotation.Pitch = FMath::ClampAngle(PreviousFramingViewRotation.Pitch, ViewPitchMin, ViewPitchMax);
	}
	const UTerLockOnComponent* LockOnComponent = GetLockOnComponent();
	FVector TargetLocation;
	const bool bHasTarget = LockOnComponent && LockOnComponent->GetLockOnTargetLocation(TargetLocation);
	if (bHasTarget)
	{
		FRotator DesiredRotation = (TargetLocation - PivotLocation).Rotation();
		DesiredRotation.Pitch += LookAtPitchOffset;
		DesiredRotation.Roll = 0.0f;
		SmoothedLookAtRotation = RotationInterpSpeed > 0.0f
			? FMath::RInterpTo(SmoothedLookAtRotation, DesiredRotation, DeltaTime, RotationInterpSpeed)
			: DesiredRotation;
		FramingBaseRotation = SmoothedLookAtRotation;
	}
	else
	{
		// Shoulder reads the control rotation written last frame, including our previous offset.
		// Remove that offset before applying its decayed value to avoid feeding it back.
		FramingBaseRotation = Super::ComputeViewRotation(PivotLocation, BaseArmLength, DeltaTime)
			- FRotator(CurrentFramingRotation.Y, CurrentFramingRotation.X, 0.0f);
		SmoothedLookAtRotation = FramingBaseRotation;
	}
	FramingBaseRotation.Pitch = FMath::ClampAngle(FramingBaseRotation.Pitch, ViewPitchMin, ViewPitchMax);
	FramingBaseRotation = FramingBaseRotation.GetNormalized();
	FramingPlayerLocation = PivotLocation;
	FramingTargetLocation = bHasTarget ? TargetLocation : FVector::ZeroVector;
	bFramingValid = bHasTarget && UpdateFramingProjection();
	FramingRotationLimit = FMath::Clamp(MaxFramingRotation, 0.0f, 90.0f);
	DesiredFramingRotation = FVector2D::ZeroVector;
	bRotationInsufficient = false;
	if (bFramingValid)
	{
		// Solve on the same zoomed base arm the distance stage receives.
		DesiredFramingRotation = SolveFramingRotation(PivotLocation, BaseArmLength);
		bRotationInsufficient = GetFramingOverflow(PivotLocation,
			GetFramingRotation(DesiredFramingRotation), BaseArmLength) > 0.0f;
	}
	const bool bHadFramingRotation = !CurrentFramingRotation.IsNearlyZero();
	CurrentFramingRotation.X = FTerCameraFraming::InterpolateCorrection(
		CurrentFramingRotation.X, DesiredFramingRotation.X, DeltaTime, FramingRotationEntrySpeed, FramingRotationReturnSpeed);
	CurrentFramingRotation.Y = FTerCameraFraming::InterpolateCorrection(
		CurrentFramingRotation.Y, DesiredFramingRotation.Y, DeltaTime, FramingRotationEntrySpeed, FramingRotationReturnSpeed);
	// Per-axis interpolation can leave the budget disk while the desired direction changes.
	const double CurrentMagnitude = CurrentFramingRotation.Size();
	if (CurrentMagnitude > FramingRotationLimit)
	{
		CurrentFramingRotation *= FramingRotationLimit / CurrentMagnitude;
	}
	FRotator FramedRotation = GetFramingRotation(CurrentFramingRotation);
	const bool bLimitFramingView = bHasTarget && MaxFramingViewRotationSpeed > 0.0f
		&& (bHadFramingRotation || !CurrentFramingRotation.IsNearlyZero() || bFramingViewRotationLimited);
	bFramingViewRotationLimited = false;
	if (bLimitFramingView)
	{
		// Limit the composed view only when framing is contributing, including its settling tail.
		// Below the cap the existing tracking and framing interpolation pass through unchanged.
		const FRotator Delta = (FramedRotation - PreviousFramingViewRotation).GetNormalized();
		const double AngularStep = FVector2D(Delta.Yaw, Delta.Pitch).Size();
		const double MaxStep = MaxFramingViewRotationSpeed * FMath::Max(0.0f, DeltaTime);
		if (AngularStep > MaxStep)
		{
			const double Scale = MaxStep / AngularStep;
			FramedRotation = PreviousFramingViewRotation + FRotator(Delta.Pitch * Scale, Delta.Yaw * Scale, 0.0f);
			FramedRotation.Pitch = FMath::ClampAngle(FramedRotation.Pitch, ViewPitchMin, ViewPitchMax);
			FramedRotation.Roll = 0.0f;
			FramedRotation = FramedRotation.GetNormalized();
			bFramingViewRotationLimited = true;
		}
	}
	PreviousFramingViewRotation = FramedRotation;
	return FramedRotation;
}

float UTerCameraMode_LockOn::ComputeFinalArmLength(
	const FVector& PivotLocation, const FRotator& ViewRotation, float BaseArmLength, float DeltaTime)
{
	// Once admitted, keep the distance stage active while rotation alone remains insufficient.
	// A moving desired rotation must not alternate the distance demand between zero and its solution.
	const float DistanceEntryTolerance = FMath::Clamp(FramingDistanceRotationTolerance,
		TerCameraMode_LockOnPrivate::RotationTolerance, 90.0f);
	const FRotator RemainingRotation = (GetFramingRotation(DesiredFramingRotation) - ViewRotation).GetNormalized();
	const bool bRotationReached = FVector2D(RemainingRotation.Yaw, RemainingRotation.Pitch).SizeSquared()
		<= FMath::Square(DistanceEntryTolerance);
	bDistanceCorrectionActive = bFramingValid && bRotationInsufficient
		&& (bDistanceCorrectionActive || bRotationReached);
	const FVector Points[] = {FramingPlayerLocation, FramingTargetLocation};
	const float DesiredDistance = bDistanceCorrectionActive
		? MakeFramingContext(PivotLocation, Points).SolveDistance(ViewRotation, BaseArmLength, MaxFramingDistance) : 0.0f;
	CurrentFramingDistance = FMath::Clamp(FTerCameraFraming::InterpolateCorrection(
		CurrentFramingDistance, DesiredDistance, DeltaTime, FramingDistanceEntrySpeed, FramingDistanceReturnSpeed),
		0.0f, FMath::Max(0.0f, MaxFramingDistance));
	if (bDrawFramingDebug)
	{
		DebugBaseArmLength = BaseArmLength;
		DebugCandidateCameraLocation = PivotLocation - ViewRotation.Vector() * FMath::Max(0.0f, BaseArmLength + CurrentFramingDistance)
			+ ViewRotation.RotateVector(FVector(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset));
	}
	return BaseArmLength + CurrentFramingDistance;
}

void UTerCameraMode_LockOn::DrawDebug(UCanvas* Canvas) const
{
	Super::DrawDebug(Canvas);
#if !UE_BUILD_SHIPPING
	if (!bDrawFramingDebug || !GEngine || Canvas->ClipX <= 0.0f || Canvas->ClipY <= 0.0f)
	{
		return;
	}
	Canvas->SetDrawColor(FColor::White);
	Canvas->DrawText(GEngine->GetSmallFont(), TEXT("LockOn: P=player (cyan), T=target (orange), RED=outside. Box=solver, Cross=rendered view"),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 80.0f));
	if (!bFramingValid)
	{
		Canvas->DrawText(GEngine->GetSmallFont(), TEXT("LockOn framing: no target or projection unavailable"),
			20.0f, FMath::Max(0.0f, Canvas->ClipY - 60.0f));
		return;
	}

	// Canvas may already be constrained. Fit the camera's content rectangle to either canvas layout.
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

	const FVector Points[] = {FramingPlayerLocation, FramingTargetLocation};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
	{
		const FString Name = Index == 0 ? TEXT("P") : TEXT("T");
		const FColor Color = Index == 0 ? FColor::Cyan : FColor::Orange;
		const FVector Local = View.Rotation.UnrotateVector(Points[Index] - DebugCandidateCameraLocation);
		const FVector Rendered = Canvas->Project(Points[Index]);
		for (int32 Projection = 0; Projection < 2; ++Projection)
		{
			const bool bSolver = Projection == 0;
			const bool bBehind = bSolver ? Local.X <= UE_SMALL_NUMBER : Rendered.Z <= 0.0;
			FVector2D Position;
			if (bBehind)
			{
				Position = FVector2D(20.0 + Projection * 220.0, 40.0 + Index * 55.0);
			}
			else if (bSolver)
			{
				const FVector2D Normalized(Local.Y / (Local.X * FramingTanHalfFOV.X), -Local.Z / (Local.X * FramingTanHalfFOV.Y));
				Position = ContentOrigin + (Normalized + FVector2D::UnitVector) * 0.5 * ContentSize;
			}
			else
			{
				Position = FVector2D(Rendered.X, Rendered.Y);
			}
			const bool bInside = !bBehind && Position.X >= SafeMin.X && Position.X <= SafeMax.X
				&& Position.Y >= SafeMin.Y && Position.Y <= SafeMax.Y;
			const FString Label = Name + (bSolver ? TEXT(" solver") : TEXT(" view"))
				+ (bBehind ? TEXT(" BEHIND") : (bInside ? TEXT(" IN") : TEXT(" OUT")));
			TerCameraMode_LockOnPrivate::DrawFramingMarker(Canvas, Position, Label, bInside ? Color : FColor::Red, bSolver);
		}
	}
	Canvas->SetDrawColor(FColor::White);
	Canvas->DrawText(GEngine->GetSmallFont(), FString::Printf(
		TEXT("Rotation %.2f / %.2f deg (BP max %.2f) | Distance +%.1f / %.1f cm | Base arm %.1f cm"),
		CurrentFramingRotation.Size(), FramingRotationLimit, MaxFramingRotation, CurrentFramingDistance, MaxFramingDistance, DebugBaseArmLength),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 60.0f));
	Canvas->DrawText(GEngine->GetSmallFont(), TEXT("Solver: profile FOV, before collision / stack blend / FOV effects. View: actual Canvas projection."),
		20.0f, FMath::Max(0.0f, Canvas->ClipY - 40.0f));
#endif
}

FTerCameraFraming UTerCameraMode_LockOn::MakeFramingContext(const FVector& PivotLocation, TConstArrayView<FVector> Points) const
{
	FTerCameraFraming Context;
	Context.Points = Points;
	Context.PivotLocation = PivotLocation;
	Context.Offset = FVector(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset);
	Context.BaseRotation = FramingBaseRotation;
	Context.TanHalfFOV = FramingTanHalfFOV;
	Context.SafeAreaMargin = SafeAreaMargin;
	Context.RotationLimit = FramingRotationLimit;
	Context.ViewPitchMin = ViewPitchMin;
	Context.ViewPitchMax = ViewPitchMax;
	return Context;
}

bool UTerCameraMode_LockOn::UpdateFramingProjection()
{
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	return FTerCameraFraming::ComputeProjection(GetTerCameraComponent(), Controller, CurrentProfile.FieldOfView, FramingTanHalfFOV);
}

float UTerCameraMode_LockOn::GetFramingOverflow(const FVector& PivotLocation, const FRotator& Rotation, float ArmLength) const
{
	const FVector Points[] = {FramingPlayerLocation, FramingTargetLocation};
	return MakeFramingContext(PivotLocation, Points).GetOverflow(Rotation, ArmLength);
}

FVector2D UTerCameraMode_LockOn::SolveFramingRotation(const FVector& PivotLocation, float ArmLength) const
{
	const FVector Points[] = {FramingPlayerLocation, FramingTargetLocation};
	return MakeFramingContext(PivotLocation, Points).SolveRotation(ArmLength);
}

FRotator UTerCameraMode_LockOn::GetFramingRotation(const FVector2D& Offset) const
{
	return MakeFramingContext(FVector::ZeroVector, TConstArrayView<FVector>()).GetRotation(Offset);
}

void UTerCameraMode_LockOn::ResetFraming()
{
	CurrentFramingRotation = FVector2D::ZeroVector;
	DesiredFramingRotation = FVector2D::ZeroVector;
	CurrentFramingDistance = 0.0f;
	bFramingValid = false;
	bRotationInsufficient = false;
	bDistanceCorrectionActive = false;
	bFramingViewRotationLimited = false;
}

void UTerCameraMode_LockOn::ApplySpatialTransition(const FTransform& Transform)
{
	Super::ApplySpatialTransition(Transform);
	const double Yaw = Transform.Rotator().Yaw;
	SmoothedLookAtRotation.Yaw = FRotator::NormalizeAxis(SmoothedLookAtRotation.Yaw + Yaw);
	FramingBaseRotation.Yaw = FRotator::NormalizeAxis(FramingBaseRotation.Yaw + Yaw);
	PreviousFramingViewRotation.Yaw = FRotator::NormalizeAxis(PreviousFramingViewRotation.Yaw + Yaw);
	FramingPlayerLocation = Transform.TransformPosition(FramingPlayerLocation);
	FramingTargetLocation = Transform.TransformPosition(FramingTargetLocation);
#if !UE_BUILD_SHIPPING
	DebugCandidateCameraLocation = Transform.TransformPosition(DebugCandidateCameraLocation);
#endif
}
