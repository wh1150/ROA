#pragma once

#include "Camera/TerCameraMode_Shoulder.h"
#include "TerCameraMode_LockOn.generated.h"

class UTerCombatComponent;

/**
 * Shoulder view that aims the control rotation at the combat component's lock-on target.
 *
 * Look input is read as the change in control rotation since the camera last wrote it, so the
 * existing look bindings keep working. Inside the soft zone the input offsets the view freely,
 * near the edge it meets resistance, and pushing further asks the combat component to switch
 * to a target in that direction.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_LockOn : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

public:
	UTerCameraMode_LockOn();

	virtual void OnActivation() override;

protected:
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float DeltaTime) override;

	void UpdateSoftZone(float DeltaTime);
	UTerCombatComponent* GetCombatComponent() const;

	/** Pitch added to the look-at rotation. Negative values look slightly down at the target. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On")
	float LookAtPitchOffset = -8.0f;

	/** How fast the view follows the target. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On", meta=(ClampMin="0.0"))
	float RotationInterpSpeed = 10.0f;

	/** Maximum look offset from the target, in degrees (X = yaw, Y = pitch). */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone")
	FVector2D SoftZoneExtent = FVector2D(12.0f, 6.0f);

	/** Fraction of the soft zone that moves freely before resistance starts. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ResistanceStartRatio = 0.5f;

	/** Fraction of the soft zone at which outward input starts building switch pressure. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SwitchZoneRatio = 0.9f;

	/** Outward look input (degrees) accumulated at the edge before a target switch is requested. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone", meta=(ClampMin="0.0"))
	float SwitchInputThreshold = 6.0f;

	/** Minimum time between switch requests. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone", meta=(ClampMin="0.0", Units="s"))
	float SwitchCooldown = 0.3f;

	/** How fast the offset returns to the target once look input stops. Zero keeps the offset. */
	UPROPERTY(EditDefaultsOnly, Category="Lock On|Soft Zone", meta=(ClampMin="0.0"))
	float ReturnSpeed = 3.0f;

private:
	mutable TWeakObjectPtr<UTerCombatComponent> CachedCombatComponent;

	FRotator SmoothedLookAtRotation = FRotator::ZeroRotator;

	/** Current look offset in degrees (X = yaw, Y = pitch). */
	FVector2D SoftOffset = FVector2D::ZeroVector;

	/** Signed outward input accumulated at the soft zone edge (X = yaw, Y = pitch). */
	FVector2D SwitchPressure = FVector2D::ZeroVector;

	double LastSwitchRequestTime = -UE_BIG_NUMBER;
};
