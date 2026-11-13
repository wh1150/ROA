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

public:
	virtual void ApplySpatialTransition(const FTransform& Transform) override;
	virtual void DrawDebug(UCanvas* Canvas) const override;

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
	float FramingSearchRadius = 5000.0f;

	/** Maximum centroid displacement as a fraction of the actual zoomed base arm. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="0.9"))
	float MaxCentroidOffsetRatio = 0.3f;

	/** Zero disables the priority sector. Its radius, including exit slack, never exceeds the ignore distance. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Priority", meta=(ClampMin="0.0", Units="cm"))
	float PriorityRadius = 600.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Priority", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float PriorityHalfAngle = 45.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Priority", meta=(ClampMin="0.0", Units="cm"))
	float PriorityRadiusExitMargin = 50.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Priority", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float PriorityAngleExitMargin = 5.0f;

	/** Ranking only; centroid weights remain distance-only. Zero restores distance ranking within each priority tier. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TargetAngleWeightRatio = 0.5f;

	/** Before collision: limits centroid travel; cannot fix a base arm already shorter than this clearance. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", Units="cm"))
	float MinPlayerCameraDistance = 150.0f;

	/** Enable ShowDebug Camera to draw the non-Shipping overlay and world geometry. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing|Debug")
	bool bDrawFramingDebug = false;

	/** A rejected target must stay feasible with the extra margin for this long before rejoining. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", Units="s"))
	float FramingReentryDelay = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", ClampMax="0.1"))
	float FramingReentryMargin = 0.02f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="1"))
	int32 MaxFramingTargets = 5;

	/** Acquisition interval in real seconds. Zero refreshes every camera update. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Targets", meta=(ClampMin="0.0", Units="s"))
	float TargetQueryInterval = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Input", meta=(ClampMin="0.0", Units="s"))
	float AutoCorrectionResumeDelay = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="0.45"))
	FVector2D SafeAreaMargin = FVector2D(0.2f, 0.1f);

	/** Combined yaw/pitch correction budget relative to the persistent manual orbit. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float MaxFramingRotation = 80.0f;

	/** Automatic pitch correction limit in either direction relative to the manual orbit. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float MaxFramingPitch = 5.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", Units="deg/s"))
	float MaxFramingViewRotationSpeed = 180.0f;

	UPROPERTY(EditDefaultsOnly, AdvancedDisplay, Category="Combat|Framing", meta=(ClampMin="0.01", ClampMax="90.0", Units="deg"))
	float FramingDistanceRotationTolerance = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0", Units="cm"))
	float MaxFramingDistance = 300.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingRotationEntrySpeed = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingRotationReturnSpeed = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceEntrySpeed =1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float FramingDistanceReturnSpeed = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float CentroidEntrySpeed = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Framing", meta=(ClampMin="0.0"))
	float CentroidReturnSpeed = 0.5f;

private:
	void UpdateManualRotation();
	void AbsorbRotationCorrection();
	void UpdateFramingTargets(const FVector& PlayerPivot);
	FVector ComputeCentroidOffset(const FVector& PlayerPivot) const;
	FVector PreviewCentroidOffset(const FVector& DesiredOffset, float DeltaTime) const;
	float GetCentroidOffsetLimit(const FVector& PlayerPivot) const;
	FVector FilterFramingTargets(const FVector& PlayerPivot, float DeltaTime);
	FTerCameraFraming MakeFramingContext(const FVector& PivotLocation) const;

	struct FTargetEvaluation
	{
		TWeakObjectPtr<AActor> Actor;
		FVector Point;
		float DistanceWeight = 0.0f;
		float AngleWeight = 0.0f;
		float Score = 0.0f;
		bool bPriority = false;
		bool bSelected = false;
	};
	FTargetEvaluation EvaluateTarget(AActor* Target, const FVector& Point, const FVector& PlayerPivot);
	TArray<TWeakObjectPtr<AActor>> CandidateTargets;
	TArray<FTargetEvaluation> TargetEvaluations;
	TSet<TWeakObjectPtr<AActor>> PriorityTargets;
	TArray<FVector> FramingPoints;
	TArray<TWeakObjectPtr<AActor>> FramingPointActors;
	TArray<float> FramingPointWeights;
	/** Negative time means still infeasible; otherwise stores the start of continuous feasibility. */
	TMap<TWeakObjectPtr<AActor>, double> RejectedFramingTargets;
	FRotator ManualRotation = FRotator::ZeroRotator;
	/** Screen direction captured before this frame's automatic correction is solved. */
	FRotator TargetEvaluationRotation = FRotator::ZeroRotator;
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
#if !UE_BUILD_SHIPPING
	FVector DebugDesiredCentroid = FVector::ZeroVector;
	FVector DebugPlayerPivot = FVector::ZeroVector;
	FVector DebugCandidateCameraLocation = FVector::ZeroVector;
#endif
};
