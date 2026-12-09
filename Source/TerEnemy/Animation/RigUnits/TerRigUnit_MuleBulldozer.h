#pragma once

#include "CoreMinimal.h"
#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleBulldozer.generated.h"

namespace Ter::MuleRig
{
	inline constexpr double LeftBraceAngle = -18.0 * UE_DOUBLE_PI / 180.0;
	inline constexpr double RightPlant = 0.8 / 2.2;
	inline constexpr double LeftRelease = RightPlant;
	inline constexpr double BulldozerSlamTravel = 95.0;
	inline constexpr double BulldozerCrest = 2.0 / 3.0;
	inline constexpr double BulldozerAuthoredReboundSeconds = 1.37;
	inline constexpr double BulldozerPullbackSeconds = 18.0 / 60.0;
	inline constexpr double BulldozerDefaultHoldSeconds = 0.30 + BulldozerPullbackSeconds;
	inline constexpr double BulldozerPullbackDistance = 34.0;
	inline constexpr double BulldozerToeOff = BulldozerCrest * (HeavyPlant::FrontPushEnd - HeavyPlant::Loaded) / (HeavyPlant::Apex - HeavyPlant::Loaded);
	inline constexpr double BulldozerWindupPose = -1.5;
	inline constexpr double BulldozerFourFootPlant = -3.0;
	inline constexpr double BulldozerDriveEnd = 0.28;
	TERENEMY_API double GetBulldozerCrest();
	/** Map the desired chassis height to the corresponding pose on each side of the crest. */
	TERENEMY_API double GetBulldozerPlaybackProgress(double Seconds, double RiseSeconds, double FallSeconds);
	/** Forward travel starts when the front feet finish pushing. */
	inline double GetBulldozerSlamTravel(double Progress)
	{
		return BulldozerSlamTravel * FMath::Clamp((Progress - BulldozerToeOff) / (1.0 - BulldozerToeOff), 0.0, 1.0);
	}
	/** A single rebound arc, from pushing off to impact; no held apex. */
	TERENEMY_API FVector GetBulldozerReboundPose(double Progress, double FrontReleaseProgress = 0.0, double RiseSeconds = 0.58);
	/** The crossed wrist takes the strike, then the rear legs load for the dash. */
	TERENEMY_API FVector GetBulldozerImpactPose(double Seconds, double HoldSeconds = BulldozerDefaultHoldSeconds);
	TERENEMY_API FVector GetBulldozerRecoveryPose(double Progress);
	TERENEMY_API double GetBulldozerSlideWeight(double Progress);
	TERENEMY_API double GetBulldozerDashDistanceAlpha(double Progress);
	TERENEMY_API FVector4d GetBulldozerSlideRearAngles(int32 RearIndex);
	inline constexpr double BulldozerFloorZ = -2.275037;
	TERENEMY_API FVector4d GetBulldozerJointAngles(int32 Side);
	TERENEMY_API FVector4d GetBulldozerClosingHinges(int32 Side, const FVector4d& From, double Weight, double PosePhase, double& WristWeight);
	TERENEMY_API FVector GetBulldozerToeContact(int32 Side, const FTransform& Body);
	TERENEMY_API FVector GetBulldozerGroundContact(const FTransform& Body);
	TERENEMY_API FVector GetBulldozerRaisedPlate(const FTransform& Body);
	TERENEMY_API double GetBulldozerRecoveryStep(int32 Side, double Progress);
	TERENEMY_API FVector2D GetBulldozerRecoveryFootAngles(int32 Side);
	TERENEMY_API FVector GetBulldozerRecoveryContact(int32 Side);
	TERENEMY_API FTransform GetBulldozerPreparationBody(double Alpha);
	TERENEMY_API FTransform GetBulldozerBodyPose(const FVector& Pose);
	/** Captured Blender reference, converted to the game's independent hinge coordinates. */
	TERENEMY_API FVector2D GetBulldozerFootAngles(int32 Side);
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
	/** X: closure, Y: toe release or negative chassis pullback, Z: -6..-7 recovery, -4..-5 impact, -2..-3 lift, -1.5 loading, -1 idle, 0..1 dash. */
	UPROPERTY(meta = (Input)) FVector Pose = FVector(0, 0, -1);
	/** Attack's additive low body pose. */
	UPROPERTY(meta = (Input)) FTransform BodyPresentation = FTransform::Identity;
	/** Ordinary gait contacts, preserved when inactive. */
	UPROPERTY(meta = (Input)) TArray<FTransform> WalkingTargets;
	/** Blended attack contacts in rig global space, FL/FR/BL/BR. */
	UPROPERTY(meta = (Output)) TArray<FTransform> FootTargets;
	/** Transverse front-leg posture weight supplied to the mechanical solver. */
	UPROPERTY(meta = (Output)) double FrontBarWeight = 0.0;
	/** Toe-off to crest progress. Negative while the closed wrists brace the chassis pullback. */
	UPROPERTY(meta = (Output)) double FrontLiftWeight = 0.0;
	/** Negative outside recovery; otherwise right step, left step, then planted stand-up. */
	UPROPERTY(meta = (Output)) double RecoveryProgress = -1.0;
	/** -3 loads all four treads, -2 drives on the rear treads, -1 braces the rears; positive values blend into the slide. */
	UPROPERTY(meta = (Output)) double RearSlideWeight = 0.0;

	// World contacts inherited from the gait, including the forefeet rolling off the floor.
	UPROPERTY() TArray<FVector> PlantWorld;
	// The plants and rig frame as first captured. A turning attack swings the rear stance with the rig about the rest hind
	// midpoint; one rear foot at a time steps after it (RearStepper, INDEX_NONE while both are planted).
	UPROPERTY() TArray<FVector> PlantAnchor;
	UPROPERTY() FTransform PlantToWorld = FTransform::Identity;
	UPROPERTY() int32 RearStepper = INDEX_NONE;
	UPROPERTY() double RearStepTime = 0.0;
	UPROPERTY() FVector RearSwingStart = FVector::ZeroVector;
	UPROPERTY() bool bRearLandedThisFrame = false;

	// Last attack pose in rig space, used when a hit interrupts the crossed-arm attack.
	UPROPERTY() FTransform ExitBody;
	UPROPERTY() TArray<FTransform> ExitFeet;
	UPROPERTY() FVector ExitWeights = FVector::ZeroVector;
	UPROPERTY() double ExitTime = -1.0;

};
