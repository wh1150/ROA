#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UTerCameraComponent;

/** Per-call framing geometry only; modes own all temporal state and BP tuning. */
struct FTerCameraFraming
{
	TConstArrayView<FVector> Points;
	FVector PivotLocation = FVector::ZeroVector;
	FVector Offset = FVector::ZeroVector;
	FRotator BaseRotation = FRotator::ZeroRotator;
	FVector2D TanHalfFOV = FVector2D::UnitVector;
	FVector2D SafeAreaMargin = FVector2D(0.1f, 0.1f);
	float RotationLimit = 15.0f;
	float ViewPitchMin = -89.0f;
	float ViewPitchMax = 89.0f;

	static bool ComputeProjection(const UTerCameraComponent* Camera, const APlayerController* Controller,
		float FieldOfView, FVector2D& OutTanHalfFOV);
	static float InterpolateCorrection(float Current, float Desired, float DeltaTime, float EntrySpeed, float ReturnSpeed);
	float GetOverflow(const FRotator& Rotation, float ArmLength) const;
	FVector2D SolveRotation(float ArmLength) const;
	FRotator GetRotation(const FVector2D& Correction) const;
	float SolveDistance(const FRotator& Rotation, float BaseArmLength, float MaxDistance) const;
	/** Feasibility only; does not change the rotation-first solution used by lock-on. */
	bool CanFrameWithinLimits(float BaseArmLength, float MaxDistance) const;
};
