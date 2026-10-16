#pragma once

#include "Camera/Mode/TerCameraMode_Shoulder.h"
#include "TerCameraMode_Combat.generated.h"

class UTerLockOnComponent;
struct FTerCameraFraming;

/** Free orbit around the player/nearby enemies, with rotation-first safe-area framing. */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_Combat : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

protected:
	virtual float ComputeBaseArmLength(float DeltaTime) override;
	virtual FVector ComputeCameraPivotLocation(const FVector& PlayerPivot, float DeltaTime) override;
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime) override;
	virtual float ComputeFinalArmLength(const FVector& PivotLocation, const FRotator& ViewRotation,
		float BaseArmLength, float DeltaTime) override;

	/** Absolute player weight relative to a target's maximum weight of one. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.01"))
	float PlayerFramingWeight = 1.0f;

	/** Target weight decreases linearly from one to zero at this distance. Existing BP radius values are retained. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(DisplayName="Framing Ignore Distance", ClampMin="0.0", Units="cm"))
	float FramingSearchRadius = 1500.0f;

	/** Maximum centroid displacement as a fraction of the actual zoomed base arm. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="0.9"))
	float MaxCentroidOffsetRatio = 0.5f;

	/** A rejected target must stay feasible with the extra margin for this long before rejoining. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", Units="s"))
	float FramingReentryDelay = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", ClampMax="0.1"))
	float FramingReentryMargin = 0.02f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="1"))
	int32 MaxFramingTargets = 3;

	/** Acquisition interval in real seconds. Zero refreshes every camera update. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", Units="s"))
	float TargetQueryInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Input", meta=(ClampMin="0.0", Units="s"))
	float AutoCorrectionResumeDelay = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="0.45"))
	FVector2D SafeAreaMargin = FVector2D(0.1f, 0.1f);

	/** Combined yaw/pitch correction budget relative to the persistent manual orbit. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float MaxFramingRotation = 15.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", Units="deg/s"))
	float MaxFramingViewRotationSpeed = 180.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.01", ClampMax="90.0", Units="deg"))
	float FramingDistanceRotationTolerance = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", Units="cm"))
	float MaxFramingDistance = 300.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingRotationEntrySpeed = 15.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingRotationReturnSpeed = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceEntrySpeed = 12.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceReturnSpeed = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float CentroidEntrySpeed = 12.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float CentroidReturnSpeed = 3.0f;

private:
	void UpdateManualRotation();
	void AbsorbRotationCorrection();
	void UpdateFramingTargets();
	FVector ComputeCentroidOffset(const FVector& PlayerPivot) const;
	FVector PreviewCentroidOffset(const FVector& DesiredOffset, float DeltaTime) const;
	float GetCentroidOffsetLimit(const FVector& PlayerPivot) const;
	FVector FilterFramingTargets(const FVector& PlayerPivot, float DeltaTime);
	FTerCameraFraming MakeFramingContext(const FVector& PivotLocation) const;

	TArray<TWeakObjectPtr<AActor>> FramingTargets;
	TArray<FVector> FramingPoints;
	TArray<TWeakObjectPtr<AActor>> FramingPointActors;
	TArray<float> FramingPointWeights;
	/** Negative time means still infeasible; otherwise stores the start of continuous feasibility. */
	TMap<TWeakObjectPtr<AActor>, double> RejectedFramingTargets;
	FRotator ManualRotation = FRotator::ZeroRotator;
	FVector2D CurrentRotationCorrection = FVector2D::ZeroVector;
	FVector2D DesiredRotationCorrection = FVector2D::ZeroVector;
	FVector2D TanHalfFOV = FVector2D::UnitVector;
	FVector CurrentCentroidOffset = FVector::ZeroVector;
	float CurrentExtraDistance = 0.0f;
	float FrameBaseArmLength = 0.0f;
	double NextTargetQueryTime = 0.0;
	double AutoCorrectionResumeTime = 0.0;
	bool bHadLockOnTarget = false;
	bool bFramingValid = false;
	bool bRotationInsufficient = false;
	bool bDistanceCorrectionActive = false;
	bool bManualOverride = false;
	bool bWasTopOfStack = false;
};
