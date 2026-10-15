#pragma once

#include "Camera/Mode/TerCameraMode_Shoulder.h"
#include "TerCameraMode_LockOn.generated.h"

class UTerLockOnComponent;

/**
 * Shoulder view that aims the control rotation at the lock-on component's target.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_LockOn : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

public:
	UTerCameraMode_LockOn();

protected:
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float DeltaTime) override;

	UTerLockOnComponent* GetLockOnComponent() const;

	/** Pitch added to the look-at rotation. Negative values look slightly down at the target. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On")
	float LookAtPitchOffset = -8.0f;

	/** How fast the view follows the target. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On", meta=(ClampMin="0.0"))
	float RotationInterpSpeed = 10.0f;

private:
	mutable TWeakObjectPtr<UTerLockOnComponent> CachedLockOnComponent;

	FRotator SmoothedLookAtRotation = FRotator::ZeroRotator;
};
