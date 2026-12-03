#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleBulldozer.generated.h"

namespace Ter::MuleRig
{
	inline constexpr double LeftBraceAngle = -18.0 * UE_DOUBLE_PI / 180.0;
	inline constexpr double RightPlant = 0.8 / 2.2;
	inline constexpr double LeftRelease = RightPlant;
	inline constexpr double BulldozerSlamTravel = 95.0;
	/** Horizontal throw starts at the end of the planted third of the rebound. */
	inline double GetBulldozerSlamTravel(double Progress)
	{
		return BulldozerSlamTravel * FMath::Clamp((Progress * 3.0 - 1.0) * 0.5, 0.0, 1.0);
	}
	/** A single rebound arc, from pushing off to impact; no held apex. */
	TERENEMY_API FVector GetBulldozerReboundPose(double Progress, double FrontReleaseProgress = 0.0);
	/** Brief grounded recoil after impact, settled before the dash. */
	TERENEMY_API FVector GetBulldozerImpactPose(double Seconds);
	TERENEMY_API FVector GetBulldozerRecoveryPose(double Progress);
	TERENEMY_API double GetBulldozerSlideWeight(double Progress);
	TERENEMY_API double GetBulldozerDashDistanceAlpha(double Progress);
	TERENEMY_API FVector4d GetBulldozerSlideRearAngles(int32 RearIndex);
	TERENEMY_API double GetBulldozerRecoveryStep(int32 Side, double Progress);
	TERENEMY_API FVector2D GetBulldozerRecoveryFootAngles(int32 Side);
	TERENEMY_API FVector GetBulldozerRecoveryContact(int32 Side);
	TERENEMY_API FTransform GetBulldozerPreparationBody(double Alpha);
	TERENEMY_API FTransform GetBulldozerBodyPose(const FVector& Pose);
	/** Captured Blender reference, converted to the game's independent hinge coordinates. */
	TERENEMY_API FVector4d GetBulldozerJointAngles(int32 Side);
	TERENEMY_API FVector2D GetBulldozerFootAngles(int32 Side);
	TERENEMY_API FVector GetBulldozerPoseContact(int32 Side, const FTransform& BodyPose);
}

/** Independent front-bar attack pose, applied after walking and before the mechanical solver. */
USTRUCT(meta = (DisplayName = "MULE Bulldozer", Category = "Ter|MULE"))
struct TERENEMY_API FRigUnit_MuleBulldozer : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()
	RIGVM_METHOD()
	virtual void Execute() override;

	/** Optional root control defining the attack's local frame. */
	UPROPERTY(meta = (Input)) FName RootControl = NAME_None;
	/** Body bone positioned by the attack. */
	UPROPERTY(meta = (Input)) FName PelvisBone = TEXT("Body_008");
	/** X: closure, Y: front-leg tuck, Z: -6..-7 recovery, -4..-5 impact, -2..-3 rebound, -1 grounded, 0..1 dash. */
	UPROPERTY(meta = (Input)) FVector Pose = FVector(0, 0, -1);
	/** Attack's additive low body pose. */
	UPROPERTY(meta = (Input)) FTransform BodyPresentation = FTransform::Identity;
	/** Ordinary gait contacts, preserved when inactive. */
	UPROPERTY(meta = (Input)) TArray<FTransform> WalkingTargets;
	/** Blended attack contacts in rig global space, FL/FR/BL/BR. */
	UPROPERTY(meta = (Output)) TArray<FTransform> FootTargets;
	/** Transverse front-leg posture weight supplied to the mechanical solver. */
	UPROPERTY(meta = (Output)) double FrontBarWeight = 0.0;
	/** Fold the front legs upward before closing the transverse bar. */
	UPROPERTY(meta = (Output)) double FrontLiftWeight = 0.0;
	/** Negative outside recovery; otherwise right step, left step, then planted stand-up. */
	UPROPERTY(meta = (Output)) double RecoveryProgress = -1.0;
	/** Both hind legs extend once into the authored slide, then replant during recovery. */
	UPROPERTY(meta = (Output)) double RearSlideWeight = 0.0;
};
