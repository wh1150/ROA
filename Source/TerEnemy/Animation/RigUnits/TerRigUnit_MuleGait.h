// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleGait.generated.h"

/** Persistent per-foot state of the MULE gait simulation (world space). */
USTRUCT()
struct TERENEMY_API FMuleGaitFootState
{
	GENERATED_BODY()

	UPROPERTY()
	FVector PlantWorld = FVector::ZeroVector;

	UPROPERTY()
	FVector LiftWorld = FVector::ZeroVector;

	UPROPERTY()
	FVector LandWorld = FVector::ZeroVector;

	UPROPERTY()
	double SwingStartPhase = 0.0;

	UPROPERTY()
	double StepHeight = 0.0;

	UPROPERTY()
	double TimeSinceLanding = 1000.0;

	UPROPERTY()
	bool bSwinging = false;
	UPROPERTY()
	bool bNeedsPlant = false;
	/** Resume from the contact controls written by an overriding attack pose. */
	UPROPERTY() bool bCapturePlantOnResume = false;
	/** Last braced toe offset from its neutral foothold, in the takeoff frame. */
	UPROPERTY() FVector JumpContactOffset = FVector::ZeroVector;
	/** Hind stance in goal space captured when a stationary stomp starts; a turning heavy plant steps past it by HindStepLead. */
	UPROPERTY() FVector HindHome = FVector::ZeroVector;
	/** Seconds into a heavy plant hind step, or negative while planted. */
	UPROPERTY() double HindStepTime = -1.0;
};

USTRUCT()
struct FMuleGaitLandingState
{
	GENERATED_BODY()
	UPROPERTY() int32 Foot = INDEX_NONE;
	UPROPERTY() FVector WorldLocation = FVector::ZeroVector;
	UPROPERTY() int32 Count = 0;
};

USTRUCT()
struct FMuleGaitAttackState
{
	GENERATED_BODY()

	UPROPERTY() int32 PreviousBrokenLegMask = 0;
	UPROPERTY() double PreviousDownedTime = -1.0;
	UPROPERTY() bool bWasLeaping = false;
	/** Carry the takeoff stance until the legs swing out near the crest. */
	UPROPERTY() double JumpStanceWeight = 0.0;
	UPROPERTY() bool bWasHeavyPlant = false;
	UPROPERTY() bool bWasCombo = false;
	UPROPERTY() FTransform LastComboBody = FTransform::Identity;
	UPROPERTY() bool bSettlingHeavyPlant = false;
	UPROPERTY() bool bSettlingJump = false;
	/** Seconds since entering the stationary stomp, or negative during ordinary gait. */
	UPROPERTY() double StationaryStompTime = -1.0;
	/** Goal transform of the previous heavy plant update, to carry released front toes with a homing body. */
	UPROPERTY() FTransform HeavyPlantGoal = FTransform::Identity;
};

/**
 * Heavy sequential four-leg gait for the MULE, replacing Epic's Locomotor.
 *
 * Feet step one at a time in FL -> BR -> FR -> BL order with a 0.75 duty
 * factor. Stance feet stay planted in world space while the body walks toward
 * RootControl (or the component when it has none) at MaxBodySpeed, so a goal
 * that moves faster than the legs allow is followed at walking pace instead of
 * dragging the feet. In game, keep the actor's movement speed and turn rate at
 * or below MaxBodySpeed / MaxTurnRate, or set MaxBodySpeed to 0 to attach the
 * body to the component. Swing: quick vertical
 * lift with the foot extending, a high arc at full extension, then an
 * ease-in slam with the foot folding. Each landing kicks a dip/pitch spring
 * on the pelvis and raises the landing outputs. Foot targets are toe tips
 * (or a shortened stump's contact) in Control Rig global space, ordered FL, FR, BL, BR.
 */
USTRUCT(meta = (DisplayName = "MULE Gait", Category = "Ter|MULE", NodeColor = "0.10 0.52 0.36"))
struct TERENEMY_API FRigUnit_MuleGait : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_MuleGait();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** Optional goal control; the body follows its offset from its initial transform. */
	UPROPERTY(meta = (Input, CustomWidget = "ControlName"))
	FName RootControl;

	/** Body bone receiving the follow, landing dip, pitch bounce, and swing roll. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName PelvisBone;

	/** Additive body pose before the leg solver; planted toe targets stay unchanged. */
	UPROPERTY(meta = (Input))
	FTransform BodyPresentation = FTransform::Identity;
	/** FL/FR/BL/BR bits selecting shortened stump contacts. */
	UPROPERTY(meta = (Input))
	int32 BrokenLegMask = 0;

	/** 0: lowered pre-combat rest; 1: fully standing. Imported rigs default to standing. */
	UPROPERTY(meta = (Input))
	double WakeProgress = 1.0;
	/** Negative while operational; otherwise elapsed time in the irreversible front-leg collapse. */
	UPROPERTY(meta = (Input))
	double DownedTime = -1.0;
	/**
	 * -1 for walking, JumpBrace for planted jump preparation, 0..1 for airborne leg spread.
	 * In the air the body sticks to the goal and the feet travel with it; on touchdown they re-plant around the body.
	 */
	UPROPERTY(meta = (Input))
	double LeapTuck = -1.0;
	static constexpr double JumpBrace = -2.0;
	/** One solve on return from the baked jump: the foot controls contain the visible landing contacts. */
	static constexpr double BakedJumpReturn = -3.0;
	static constexpr double JumpReturnCycle = 0.78;
	static constexpr double JumpReleaseHeight = 145.0; // Reachable with all four toes planted.
	static constexpr double JumpCrestBodyLift = 198.0;
	/** Seconds relative to the first jump contact, starting during the final strike. -1 outside the landing. */
	UPROPERTY(meta = (Input))
	double JumpLandingTime = -1.0;
	// Rig order FL, FR, BL, BR. Catch the forward load with diagonal support.
	static constexpr double LastJumpContact = 0.30;
	static constexpr double JumpContactTimes[4] = {0.0, 0.20, LastJumpContact, 0.10};
	/** 0..1 while LeapTuck >= 0: raises the two front feet up and forward with the body (rearing on the hind legs). Up to 2 lifts them higher. */
	UPROPERTY(meta = (Input))
	double FrontLift = 0.0;

	/** Existing carrier pin: 0 for ordinary gait, (0,1] for the original stomp, -(1 + elapsed seconds) for HeavyPlant. */
	UPROPERTY(meta = (Input, ClampMax = "1.0"))
	double StompClosure = 0.0;

	/** Seconds since the first combo windup; negative during ordinary gait. */
	UPROPERTY(meta = (Input)) double ComboStompTime = -1.0;
	/** Sweep clock; its three opening stamps share the combo's planted stance. */
	UPROPERTY(meta = (Input)) double SweepTime = -1.0;
	/** Return interrupted contacts to the ground before starting another walking step. */
	UPROPERTY(meta = (Output)) double ComboLandingProgress = 1.0;

	/** Maximum distance in centimeters the body travels per gait cycle. */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double StrideLength;

	/** Turning stride scales: X front, Y rear. Values below one shorten turning steps. */
	UPROPERTY(meta = (Input))
	FVector2D TurnStrideScales = FVector2D(0.55, 0.65);

	/** Swing apex height in centimeters for a very short step. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double StepHeightMin;

	/** Swing apex height in centimeters for a full-stride step. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double StepHeightMax;

	/** Shortest gait cycle in seconds, used at high speed. */
	UPROPERTY(meta = (Input, ClampMin = "0.1"))
	double CycleTimeMin;

	/** Longest gait cycle in seconds, used at low speed. */
	UPROPERTY(meta = (Input, ClampMin = "0.1"))
	double CycleTimeMax;

	/** Fraction of the cycle each foot spends planted. */
	UPROPERTY(meta = (Input, ClampMin = "0.75", ClampMax = "0.95"))
	double DutyFactor;

	/** Top speed in cm/s at which the body walks toward the goal. 0 attaches the body to the goal instead. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double MaxBodySpeed;

	/** Acceleration in cm/s^2 when starting, and braking toward the goal when arriving. */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double BodyAcceleration;

	/** Top turn rate in degrees/s toward the goal heading (reached over 0.5 s). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double MaxTurnRate;

	/** Face the travel direction while the goal is farther than half a stride, instead of the goal's heading. */
	UPROPERTY(meta = (Input))
	bool bFaceMoveDirection;

	/** Half-life in seconds of the body following the goal when MaxBodySpeed is 0. 0 snaps. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double BodyFollowHalfLife;

	/** Peak body drop in centimeters caused by one landing. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double LandingDipDepth;

	/** Peak pitch in degrees caused by one landing (front lands nose-down, back lands nose-up). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double LandingPitchAngle;

	/** Roll in degrees away from a foot at its swing apex (the swinging side rises). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double SwingRollAngle;

	/** Natural frequency in Hz of the body dip/pitch/roll springs. */
	UPROPERTY(meta = (Input, ClampMin = "0.1"))
	double BodySpringFrequency;

	/** Damping ratio of the body springs; below 1 rebounds after each landing. */
	UPROPERTY(meta = (Input, ClampMin = "0.05", ClampMax = "1.0"))
	double BodySpringDamping;

	/** Foot extension during swing, written to FootFolds as a negative value. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double FootExtend;

	/** Foot fold reached at touchdown, relaxing back to 0 during stance. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double LandingFold;

	/** Seconds after touchdown until Lower08 is fully compressed. */
	UPROPERTY(meta = (Input, ClampMin = "0.01"))
	double LandingCompressTime;

	/** Seconds Lower08 then takes to return from compression. */
	UPROPERTY(meta = (Input, ClampMin = "0.01"))
	double LandingRecoverTime;

	/** Planted-foot drift in centimeters that triggers settling steps while idle. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double IdleStepTolerance;

	/** Planted-foot distance in centimeters from its rest placement beyond which the cycle speeds up
	 * (down to half of CycleTimeMin) so that foot lifts sooner. Guards fast moves and turns. */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double MaxFootOffset;

	/** Re-plant every foot at its rest position and restart the cycle. */
	UPROPERTY(meta = (Input))
	bool bReset;

	/** FL, FR, BL, BR toe-tip or stump contact targets in Control Rig global space. */
	UPROPERTY(meta = (Output, DefaultArraySize = 4))
	TArray<FTransform> FootTargets;

	/** FL, FR, BL, BR foot shape: -1 extended, 0 rest, +1 folded. */
	UPROPERTY(meta = (Output, DefaultArraySize = 4))
	TArray<double> FootFolds;

	/** FL, FR, BL, BR Lower08 landing compression, 0..1. */
	UPROPERTY(meta = (Output, DefaultArraySize = 4))
	TArray<double> AnkleCompressions;

	/** Current planar speed of the body's foot centroid in cm/s. */
	UPROPERTY(meta = (Output))
	double Speed;

	/** Global gait phase, 0..1. */
	UPROPERTY(meta = (Output))
	double Phase;

	/** True on the update a foot touched down (camera shake / footstep sound). */
	UPROPERTY(meta = (Output))
	bool bLandedThisFrame;

	/** Index (FL 0, FR 1, BL 2, BR 3) of the latest foot to touch down, or -1 before any. */
	UPROPERTY(meta = (Output))
	int32 LandedFootIndex;

	/** World-space toe position of the latest touchdown. */
	UPROPERTY(meta = (Output))
	FVector LandedFootLocation;

	/** Increments on every touchdown so polling code cannot miss an event. */
	UPROPERTY(meta = (Output))
	int32 LandingCounter;

	/** True when the hierarchy and pelvis bone are valid. */
	UPROPERTY(meta = (Output))
	bool bValid;

	UPROPERTY()
	TArray<FMuleGaitFootState> Feet;

	UPROPERTY()
	FTransform BodyWorld;

	UPROPERTY()
	FVector BodyVelocity;

	UPROPERTY()
	double BodyYawRate;

	UPROPERTY()
	double DipOffset;

	UPROPERTY()
	double DipVelocity;

	UPROPERTY()
	double PitchAngle;

	UPROPERTY()
	double PitchVelocity;

	UPROPERTY()
	double RollAngle;

	UPROPERTY()
	double RollVelocity;

	UPROPERTY()
	bool bInitialized;

	UPROPERTY()
	bool bWasStepping;

	UPROPERTY()
	double GaitPhase;

	UPROPERTY()
	FMuleGaitLandingState LastLanding;

	/** Weight of the damaged moving gait and its upright stump support pose. */
	UPROPERTY(meta = (Output))
	double DamageActivity = 0.0;

	UPROPERTY()
	FMuleGaitAttackState AttackState;
};
