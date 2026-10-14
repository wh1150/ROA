#include "Camera/Mode/TerCameraMode_LockOn.h"

#include "Camera/TerCameraComponent.h"
#include "Engine/World.h"
#include "Player/Component/TerLockOnComponent.h"

UTerCameraMode_LockOn::UTerCameraMode_LockOn()
{
	BlendTime = 0.3f;
}

void UTerCameraMode_LockOn::OnActivation()
{
	Super::OnActivation();

	SoftOffset = FVector2D::ZeroVector;
	SwitchPressure = FVector2D::ZeroVector;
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

FRotator UTerCameraMode_LockOn::ComputeViewRotation(const FVector& PivotLocation, float DeltaTime)
{
	const UTerLockOnComponent* LockOnComponent = GetLockOnComponent();

	FVector TargetLocation;
	if (!LockOnComponent || !LockOnComponent->GetLockOnTargetLocation(TargetLocation))
	{
		// No target (for example while blending out after release): behave like the shoulder view.
		SmoothedLookAtRotation = Super::ComputeViewRotation(PivotLocation, DeltaTime);
		return SmoothedLookAtRotation;
	}

	FRotator DesiredRotation = (TargetLocation - PivotLocation).Rotation();
	DesiredRotation.Pitch += LookAtPitchOffset;
	DesiredRotation.Roll = 0.0f;

	if (bResetInterpolation)
	{
		// Start from where the player was looking; the stack blend smooths the rest.
		SmoothedLookAtRotation = GetPivotRotation();
	}

	SmoothedLookAtRotation = (RotationInterpSpeed > 0.0f)
		? FMath::RInterpTo(SmoothedLookAtRotation, DesiredRotation, DeltaTime, RotationInterpSpeed)
		: DesiredRotation;

	UpdateSoftZone(DeltaTime);

	FRotator ViewRotation = SmoothedLookAtRotation + FRotator(SoftOffset.Y, SoftOffset.X, 0.0f);
	ViewRotation.Pitch = FMath::ClampAngle(ViewRotation.Pitch, ViewPitchMin, ViewPitchMax);
	return ViewRotation.GetNormalized();
}

void UTerCameraMode_LockOn::UpdateSoftZone(float DeltaTime)
{
	const FRotator InputDelta = GetTerCameraComponent()->GetLookInputDelta();
	const FVector2D Input(FRotator::NormalizeAxis(InputDelta.Yaw), FRotator::NormalizeAxis(InputDelta.Pitch));

	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		const float Extent = static_cast<float>(SoftZoneExtent[Axis]);
		if (Extent <= 0.0f)
		{
			SoftOffset[Axis] = 0.0f;
			SwitchPressure[Axis] = 0.0f;
			continue;
		}

		const float AxisInput = static_cast<float>(Input[Axis]);
		float Offset = static_cast<float>(SoftOffset[Axis]);

		if (FMath::IsNearlyZero(AxisInput, 0.001f))
		{
			Offset = (ReturnSpeed > 0.0f) ? FMath::FInterpTo(Offset, 0.0f, DeltaTime, ReturnSpeed) : Offset;
			SwitchPressure[Axis] = 0.0f;
		}
		else if (Offset * AxisInput < 0.0f)
		{
			// Moving back toward the target is never resisted.
			Offset += AxisInput;
			SwitchPressure[Axis] = 0.0f;
		}
		else
		{
			const float EdgeRatio = FMath::Abs(Offset) / Extent;
			const float Resistance = 1.0f - FMath::SmoothStep(ResistanceStartRatio, 1.0f, EdgeRatio);
			Offset += AxisInput * Resistance;

			if (EdgeRatio >= SwitchZoneRatio)
			{
				SwitchPressure[Axis] += AxisInput;
			}
		}

		SoftOffset[Axis] = FMath::Clamp(Offset, -Extent, Extent);
	}

	const bool bYawSwitch = FMath::Abs(SwitchPressure.X) >= SwitchInputThreshold;
	const bool bPitchSwitch = FMath::Abs(SwitchPressure.Y) >= SwitchInputThreshold;
	if (!bYawSwitch && !bPitchSwitch)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Now - LastSwitchRequestTime < SwitchCooldown)
	{
		return;
	}

	// Screen space: +X is right, +Y is down. Positive yaw turns right, positive pitch looks up.
	const FVector2D ScreenDirection(
		bYawSwitch ? FMath::Sign(SwitchPressure.X) : 0.0f,
		bPitchSwitch ? -FMath::Sign(SwitchPressure.Y) : 0.0f);

	LastSwitchRequestTime = Now;
	SwitchPressure = FVector2D::ZeroVector;

	if (UTerLockOnComponent* LockOnComponent = GetLockOnComponent())
	{
		if (LockOnComponent->RequestSwitchLockOnTarget(ScreenDirection))
		{
			// The look-at rotation now travels to the new target; drop the offset that pointed past the old one.
			SoftOffset = FVector2D::ZeroVector;
		}
	}
}
