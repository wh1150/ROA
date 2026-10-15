#include "Camera/Mode/TerCameraMode_LockOn.h"

#include "Player/Component/TerLockOnComponent.h"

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

	FRotator ViewRotation = SmoothedLookAtRotation;
	ViewRotation.Pitch = FMath::ClampAngle(ViewRotation.Pitch, ViewPitchMin, ViewPitchMax);
	return ViewRotation.GetNormalized();
}
