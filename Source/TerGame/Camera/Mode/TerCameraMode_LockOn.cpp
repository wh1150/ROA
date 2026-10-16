#include "Camera/Mode/TerCameraMode_LockOn.h"

#include "Camera/TerCameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"

namespace TerCameraMode_LockOnPrivate
{
	constexpr int32 RotationSamples = 24;
	constexpr int32 DirectionSamples = 64;
	constexpr int32 RefinementSteps = 12;
	constexpr float RotationTolerance = 0.01f;

	float InterpolateCorrection(float Current, float Desired, float DeltaTime, float EntrySpeed, float ReturnSpeed)
	{
		// Reverse through zero using the return speed before entering the opposite direction.
		const bool bReversing = Current * Desired < 0.0f;
		const float Target = bReversing ? 0.0f : Desired;
		const float Speed = FMath::Abs(Target) > FMath::Abs(Current) ? EntrySpeed : ReturnSpeed;
		const float Result = Speed > 0.0f ? FMath::FInterpTo(Current, Target, DeltaTime, Speed) : Target;
		return FMath::IsNearlyEqual(Result, Target, RotationTolerance) ? Target : Result;
	}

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
	FramingPlayerLocation = GetPivotLocation();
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
	CurrentFramingRotation.X = TerCameraMode_LockOnPrivate::InterpolateCorrection(
		CurrentFramingRotation.X, DesiredFramingRotation.X, DeltaTime, FramingRotationEntrySpeed, FramingRotationReturnSpeed);
	CurrentFramingRotation.Y = TerCameraMode_LockOnPrivate::InterpolateCorrection(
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
	float DesiredDistance = 0.0f;
	if (bDistanceCorrectionActive && GetFramingOverflow(PivotLocation, ViewRotation, BaseArmLength) > 0.0f)
	{
		float Low = 0.0f;
		float High = FMath::Max(0.0f, MaxFramingDistance);
		if (GetFramingOverflow(PivotLocation, ViewRotation, BaseArmLength + High) <= 0.0f)
		{
			for (int32 Step = 0; Step < TerCameraMode_LockOnPrivate::RefinementSteps; ++Step)
			{
				const float Mid = (Low + High) * 0.5f;
				if (GetFramingOverflow(PivotLocation, ViewRotation, BaseArmLength + Mid) <= 0.0f)
				{
					High = Mid;
				}
				else
				{
					Low = Mid;
				}
			}
		}
		DesiredDistance = High;
	}
	CurrentFramingDistance = FMath::Clamp(TerCameraMode_LockOnPrivate::InterpolateCorrection(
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

bool UTerCameraMode_LockOn::UpdateFramingProjection()
{
	const UTerCameraComponent* Camera = GetTerCameraComponent();
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	int32 Width = 0;
	int32 Height = 0;
	if (Controller)
	{
		Controller->GetViewportSize(Width, Height);
	}
	if (!Camera || (!Camera->bConstrainAspectRatio && (Width <= 0 || Height <= 0)))
	{
		return false;
	}
	const float Aspect = Camera->bConstrainAspectRatio ? Camera->AspectRatio : static_cast<float>(Width) / Height;
	if (Aspect <= UE_SMALL_NUMBER)
	{
		return false;
	}
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	const EAspectRatioAxisConstraint AxisConstraint = LocalPlayer
		? static_cast<EAspectRatioAxisConstraint>(LocalPlayer->AspectRatioAxisConstraint) : AspectRatio_MaintainXFOV;
	const bool bMaintainY = !Camera->bConstrainAspectRatio && (AxisConstraint == AspectRatio_MaintainYFOV
		|| (AxisConstraint == AspectRatio_MajorAxisFOV && Aspect >= 1.0f));
	const float TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(CurrentProfile.FieldOfView, 5.0f, 170.0f) * 0.5f));
	// UE 5.8 interprets the view FOV as horizontal even when preserving vertical FOV.
	const float TanHalfY = Camera->AspectRatio > UE_SMALL_NUMBER ? TanHalfFOV / Camera->AspectRatio : TanHalfFOV;
	FramingTanHalfFOV = bMaintainY ? FVector2D(TanHalfY * Aspect, TanHalfY) : FVector2D(TanHalfFOV, TanHalfFOV / Aspect);
	return true;
}

float UTerCameraMode_LockOn::GetFramingOverflow(const FVector& PivotLocation, const FRotator& Rotation, float ArmLength) const
{
	const FVector Offset(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset);
	const FVector CameraLocation = PivotLocation - Rotation.Vector() * FMath::Max(0.0f, ArmLength) + Rotation.RotateVector(Offset);
	const float SafeX = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.X, 0.0, 0.45);
	const float SafeY = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.Y, 0.0, 0.45);
	float Overflow = 0.0f;
	for (const FVector& Point : {FramingPlayerLocation, FramingTargetLocation})
	{
		const FVector Local = Rotation.UnrotateVector(Point - CameraLocation);
		if (Local.X <= UE_SMALL_NUMBER)
		{
			return TNumericLimits<float>::Max();
		}
		Overflow = FMath::Max(Overflow, static_cast<float>(FMath::Abs(Local.Y) / (Local.X * FramingTanHalfFOV.X)) - SafeX);
		Overflow = FMath::Max(Overflow, static_cast<float>(FMath::Abs(Local.Z) / (Local.X * FramingTanHalfFOV.Y)) - SafeY);
	}
	return Overflow;
}

FVector2D UTerCameraMode_LockOn::SolveFramingRotation(const FVector& PivotLocation, float ArmLength) const
{
	using namespace TerCameraMode_LockOnPrivate;
	FVector2D Best = FVector2D::ZeroVector;
	float BestOverflow = GetFramingOverflow(PivotLocation, FramingBaseRotation, ArmLength);
	if (BestOverflow <= 0.0f || FramingRotationLimit <= 0.0f)
	{
		return Best;
	}

	// Search both signs of yaw and pitch against the actual orbiting camera position.
	// Each ray finds its first safe interval; compare radii across rays for the minimum correction.
	auto Consider = [&](FVector2D Candidate)
	{
		const double Magnitude = Candidate.Size();
		if (Magnitude > FramingRotationLimit)
		{
			Candidate *= FramingRotationLimit / Magnitude;
		}
		Candidate.Y = FMath::Clamp(static_cast<float>(Candidate.Y), ViewPitchMin - FramingBaseRotation.Pitch,
			ViewPitchMax - FramingBaseRotation.Pitch);
		const float Overflow = GetFramingOverflow(PivotLocation, GetFramingRotation(Candidate), ArmLength);
		if (Overflow < BestOverflow || (Overflow == BestOverflow && Candidate.SizeSquared() < Best.SizeSquared()))
		{
			Best = Candidate;
			BestOverflow = Overflow;
		}
		return Overflow;
	};
	for (int32 Direction = 0; Direction < DirectionSamples; ++Direction)
	{
		const float Angle = 2.0f * UE_PI * Direction / DirectionSamples;
		const FVector2D Ray(FMath::Cos(Angle), FMath::Sin(Angle));
		for (int32 Sample = 1; Sample <= RotationSamples; ++Sample)
		{
			float High = FramingRotationLimit * Sample / RotationSamples;
			if (BestOverflow <= 0.0f && High - FramingRotationLimit / RotationSamples > Best.Size())
			{
				break;
			}
			if (Consider(Ray * High) <= 0.0f)
			{
				float Low = FramingRotationLimit * (Sample - 1) / RotationSamples;
				for (int32 Step = 0; Step < RefinementSteps; ++Step)
				{
					const float Mid = (Low + High) * 0.5f;
					if (Consider(Ray * Mid) <= 0.0f) { High = Mid; }
					else { Low = Mid; }
				}
				break;
			}
		}
	}
	// Refine between sampled directions, including narrow feasible regions and pitch boundaries.
	float StepSize = FramingRotationLimit / RotationSamples;
	for (int32 Step = 0; Step < RefinementSteps; ++Step)
	{
		const FVector2D Center = Best;
		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				Consider(Center + FVector2D(X, Y) * StepSize);
			}
		}
		StepSize *= 0.5f;
	}
	return Best;
}

FRotator UTerCameraMode_LockOn::GetFramingRotation(const FVector2D& Offset) const
{
	FRotator Rotation = FramingBaseRotation + FRotator(Offset.Y, Offset.X, 0.0f);
	Rotation.Pitch = FMath::ClampAngle(Rotation.Pitch, ViewPitchMin, ViewPitchMax);
	Rotation.Roll = 0.0f;
	return Rotation.GetNormalized();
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
