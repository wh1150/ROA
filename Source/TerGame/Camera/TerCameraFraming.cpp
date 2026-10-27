#include "Camera/TerCameraFraming.h"

#include "Camera/TerCameraComponent.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h"

namespace TerCameraFramingPrivate
{
	constexpr int32 RotationSamples = 24;
	constexpr int32 DirectionSamples = 64;
	constexpr int32 RefinementSteps = 12;
	constexpr float RotationTolerance = 0.01f;
	constexpr double FeasibilityAngleSlack = 1.e-4; // Radians; conservatively retain near-boundary pairs.
}

float FTerCameraFraming::InterpolateCorrection(float Current, float Desired, float DeltaTime, float EntrySpeed, float ReturnSpeed)
{
	// Reverse through zero using the return speed before entering the opposite direction.
	const bool bReversing = Current * Desired < 0.0f;
	const float Target = bReversing ? 0.0f : Desired;
	const float Speed = FMath::Abs(Target) > FMath::Abs(Current) ? EntrySpeed : ReturnSpeed;
	const float Result = Speed > 0.0f ? FMath::FInterpTo(Current, Target, DeltaTime, Speed) : Target;
	return FMath::IsNearlyEqual(Result, Target, TerCameraFramingPrivate::RotationTolerance) ? Target : Result;
}

bool FTerCameraFraming::ComputeProjection(const UTerCameraComponent* Camera, const APlayerController* Controller, float FieldOfView, FVector2D& OutTanHalfFOV)
{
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
	const float TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FieldOfView, 5.0f, 170.0f) * 0.5f));
	// UE 5.8 interprets the view FOV as horizontal even when preserving vertical FOV.
	const float TanHalfY = Camera->AspectRatio > UE_SMALL_NUMBER ? TanHalfFOV / Camera->AspectRatio : TanHalfFOV;
	OutTanHalfFOV = bMaintainY ? FVector2D(TanHalfY * Aspect, TanHalfY) : FVector2D(TanHalfFOV, TanHalfFOV / Aspect);
	return true;
}

float FTerCameraFraming::GetOverflow(const FRotator& Rotation, float ArmLength) const
{
	const FRotationMatrix RotationMatrix(Rotation);
	const auto InverseRotation = RotationMatrix.GetTransposed();
	const FVector CameraOffset(RotationMatrix.TransformVector(Offset));
	const FVector CameraLocation = PivotLocation - Rotation.Vector() * FMath::Max(0.0f, ArmLength) + CameraOffset;
	const float SafeX = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.X, 0.0, 0.45);
	const float SafeY = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.Y, 0.0, 0.45);
	float Overflow = 0.0f;
	for (const FVector& Point : Points)
	{
		const FVector Local(InverseRotation.TransformVector(Point - CameraLocation));
		if (Local.X <= UE_SMALL_NUMBER)
		{
			return TNumericLimits<float>::Max();
		}
		Overflow = FMath::Max(Overflow, static_cast<float>(FMath::Abs(Local.Y) / (Local.X * TanHalfFOV.X)) - SafeX);
		Overflow = FMath::Max(Overflow, static_cast<float>(FMath::Abs(Local.Z) / (Local.X * TanHalfFOV.Y)) - SafeY);
	}
	return Overflow;
}

FVector2D FTerCameraFraming::SolveRotation(float ArmLength) const
{
	using namespace TerCameraFramingPrivate;
	FVector2D Best = FVector2D::ZeroVector;
	float BestOverflow = GetOverflow(BaseRotation, ArmLength);
	if (BestOverflow <= 0.0f || RotationLimit <= 0.0f)
	{
		return Best;
	}

	// Search both signs of yaw and pitch against the actual orbiting camera position.
	// Each ray finds its first safe interval; compare radii across rays for the minimum correction.
	auto Consider = [&](FVector2D Candidate)
	{
		const double Magnitude = Candidate.Size();
		if (Magnitude > RotationLimit)
		{
			Candidate *= RotationLimit / Magnitude;
		}
		Candidate.Y = FMath::Clamp(static_cast<float>(Candidate.Y), ViewPitchMin - BaseRotation.Pitch,
			ViewPitchMax - BaseRotation.Pitch);
		const float Overflow = GetOverflow(GetRotation(Candidate), ArmLength);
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
			float High = RotationLimit * Sample / RotationSamples;
			if (BestOverflow <= 0.0f && High - RotationLimit / RotationSamples > Best.Size())
			{
				break;
			}
			if (Consider(Ray * High) <= 0.0f)
			{
				float Low = RotationLimit * (Sample - 1) / RotationSamples;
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
	float StepSize = RotationLimit / RotationSamples;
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

FRotator FTerCameraFraming::GetRotation(const FVector2D& Correction) const
{
	FRotator Rotation = BaseRotation + FRotator(Correction.Y, Correction.X, 0.0f);
	Rotation.Pitch = FMath::ClampAngle(Rotation.Pitch, ViewPitchMin, ViewPitchMax);
	Rotation.Roll = 0.0f;
	return Rotation.GetNormalized();
}

float FTerCameraFraming::SolveDistance(const FRotator& Rotation, float BaseArmLength, float MaxDistance) const
{
	if (GetOverflow(Rotation, BaseArmLength) <= 0.0f) { return 0.0f; }
	float Low = 0.0f;
	float High = FMath::Max(0.0f, MaxDistance);
	if (GetOverflow(Rotation, BaseArmLength + High) <= 0.0f)
	{
		for (int32 Step = 0; Step < TerCameraFramingPrivate::RefinementSteps; ++Step)
		{
			const float Mid = (Low + High) * 0.5f;
			if (GetOverflow(Rotation, BaseArmLength + Mid) <= 0.0f) { High = Mid; }
			else { Low = Mid; }
		}
	}
	return High;
}

bool FTerCameraFraming::CanFrameWithinLimits(float BaseArmLength, float MaxDistance) const
{
	using namespace TerCameraFramingPrivate;
	const float MaxArmLength = BaseArmLength + FMath::Max(0.0f, MaxDistance);

	// Every orbiting camera position lies inside this pivot-centered ball.
	const double Radius = FMath::Max(0.0f, MaxArmLength) + Offset.Size();
	const float SafeX = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.X, 0.0, 0.45);
	const float SafeY = 1.0f - 2.0f * FMath::Clamp(SafeAreaMargin.Y, 0.0, 0.45);
	const double HalfWidth = SafeX * TanHalfFOV.X;
	const double HalfHeight = SafeY * TanHalfFOV.Y;
	const double MaxAngle = 2.0 * FMath::Atan(FMath::Sqrt(HalfWidth * HalfWidth + HalfHeight * HalfHeight));
	for (int32 A = 0; A < Points.Num(); ++A)
	{
		const FVector ToA = Points[A] - PivotLocation;
		const double DistanceA = ToA.Size();
		if (DistanceA <= Radius) { continue; }
		for (int32 B = A + 1; B < Points.Num(); ++B)
		{
			const FVector ToB = Points[B] - PivotLocation;
			const double DistanceB = ToB.Size();
			if (DistanceB <= Radius) { continue; }
			const double PivotAngle = FMath::Acos(FMath::Clamp(FVector::DotProduct(ToA / DistanceA, ToB / DistanceB), -1.0, 1.0));
			const double MinAngle = PivotAngle - FMath::Asin(FMath::Clamp(Radius / DistanceA, 0.0, 1.0))
				- FMath::Asin(FMath::Clamp(Radius / DistanceB, 0.0, 1.0));
			if (MinAngle > MaxAngle + FeasibilityAngleSlack) { return false; }
		}
	}

	FVector2D Best = FVector2D::ZeroVector;
	float BestOverflow = GetOverflow(BaseRotation, MaxArmLength);
	if (BestOverflow <= 0.0f) { return true; }
	if (RotationLimit <= 0.0f) { return false; }

	// Match SolveRotation's candidates and best-overflow tie break, but stop at any safe sample.
	auto Consider = [&](FVector2D Candidate)
	{
		const double Magnitude = Candidate.Size();
		if (Magnitude > RotationLimit)
		{
			Candidate *= RotationLimit / Magnitude;
		}
		Candidate.Y = FMath::Clamp(static_cast<float>(Candidate.Y), ViewPitchMin - BaseRotation.Pitch,
			ViewPitchMax - BaseRotation.Pitch);
		const float Overflow = GetOverflow(GetRotation(Candidate), MaxArmLength);
		if (Overflow < BestOverflow || (Overflow == BestOverflow && Candidate.SizeSquared() < Best.SizeSquared()))
		{
			Best = Candidate;
			BestOverflow = Overflow;
		}
		return Overflow <= 0.0f;
	};
	for (int32 Direction = 0; Direction < DirectionSamples; ++Direction)
	{
		const float Angle = 2.0f * UE_PI * Direction / DirectionSamples;
		const FVector2D Ray(FMath::Cos(Angle), FMath::Sin(Angle));
		for (int32 Sample = 1; Sample <= RotationSamples; ++Sample)
		{
			const float High = RotationLimit * Sample / RotationSamples;
			// SolveRotation bisects only after this succeeds; feasibility is already established.
			if (Consider(Ray * High)) { return true; }
		}
	}
	// No safe coarse sample: retain the same local search for narrow feasible regions.
	float StepSize = RotationLimit / RotationSamples;
	for (int32 Step = 0; Step < RefinementSteps; ++Step)
	{
		const FVector2D Center = Best;
		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				if (Consider(Center + FVector2D(X, Y) * StepSize)) { return true; }
			}
		}
		StepSize *= 0.5f;
	}
	return false;
}
