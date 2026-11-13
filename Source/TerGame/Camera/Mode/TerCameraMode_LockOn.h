#pragma once

#include "Camera/Mode/TerCameraMode_Shoulder.h"
#include "TerCameraMode_LockOn.generated.h"

class UTerLockOnComponent;
struct FTerCameraFraming;

/**
 * Shoulder view that aims the control rotation at the lock-on component's target.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_LockOn : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

public:
	UTerCameraMode_LockOn();
	virtual void ApplySpatialTransition(const FTransform& Transform) override;
	virtual void DrawDebug(UCanvas* Canvas) const override;

protected:
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime) override;
	virtual float ComputeFinalArmLength(const FVector& PivotLocation, const FRotator& ViewRotation,
		float BaseArmLength, float DeltaTime) override;

	UTerLockOnComponent* GetLockOnComponent() const;

	/** Pitch added to the look-at rotation. Negative values look slightly down at the target. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On")
	float LookAtPitchOffset = -8.0f;

	/** How fast the view follows the target. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On", meta=(ClampMin="0.0"))
	float RotationInterpSpeed = 10.0f;

	/** Fraction reserved at EACH edge: (0.1, 0.1) leaves the middle 80% of width and height. Larger values demand tighter framing. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0", ClampMax="0.45"))
	FVector2D SafeAreaMargin = FVector2D(0.1f, 0.1f);

	/** Combined yaw/pitch correction budget, relative to target tracking. Distance expansion waits until this correction is exhausted. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float MaxFramingRotation = 15.0f;

	/** Combined yaw/pitch view speed limit while framing contributes rotation. Degrees per second; zero disables the limit. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0", Units="deg/s"))
	float MaxFramingViewRotationSpeed = 180.0f;

	/** Remaining yaw/pitch error allowed before distance expansion starts. Avoids waiting for interpolation to settle completely. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.01", ClampMax="90.0", Units="deg"))
	float FramingDistanceRotationTolerance = 1.0f;

	/** Maximum EXTRA arm length after rotation is insufficient. Added to the shoulder profile distance, before collision. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0", Units="cm"))
	float MaxFramingDistance = 300.0f;

	/** Speed while rotation correction grows. Larger is faster; zero snaps. Independent of RotationInterpSpeed. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0"))
	float FramingRotationEntrySpeed = 15.0f;

	/** Speed while rotation correction shrinks. Smaller positive values return more slowly; zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0"))
	float FramingRotationReturnSpeed = 3.0f;

	/** Speed while extra distance grows. Larger is faster; zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceEntrySpeed = 12.0f;

	/** Speed while extra distance shrinks. Smaller positive values recover more slowly; zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceReturnSpeed = 2.0f;

	/** Requires ShowDebug Camera in PIE. Boxes show solver projections before collision/blending; crosses show rendered projections. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Framing|Debug")
	bool bDrawFramingDebug = false;

private:
	FTerCameraFraming MakeFramingContext(const FVector& PivotLocation, TConstArrayView<FVector> Points) const;
	bool UpdateFramingProjection();
	float GetFramingOverflow(const FVector& PivotLocation, const FRotator& Rotation, float ArmLength) const;
	FVector2D SolveFramingRotation(const FVector& PivotLocation, float ArmLength) const;
	FRotator GetFramingRotation(const FVector2D& Offset) const;
	void ResetFraming();

	mutable TWeakObjectPtr<UTerLockOnComponent> CachedLockOnComponent;

	FRotator SmoothedLookAtRotation = FRotator::ZeroRotator;
	FRotator FramingBaseRotation = FRotator::ZeroRotator;
	FRotator PreviousFramingViewRotation = FRotator::ZeroRotator;
	FVector FramingPlayerLocation = FVector::ZeroVector;
	FVector FramingTargetLocation = FVector::ZeroVector;
	FVector2D FramingTanHalfFOV = FVector2D::UnitVector;
	float FramingRotationLimit = 0.0f;
	FVector2D CurrentFramingRotation = FVector2D::ZeroVector;
	FVector2D DesiredFramingRotation = FVector2D::ZeroVector;
	float CurrentFramingDistance = 0.0f;
	bool bFramingValid = false;
	bool bRotationInsufficient = false;
	bool bDistanceCorrectionActive = false;
	bool bFramingViewRotationLimited = false;
	FVector DebugCandidateCameraLocation = FVector::ZeroVector;
	float DebugBaseArmLength = 0.0f;
};
