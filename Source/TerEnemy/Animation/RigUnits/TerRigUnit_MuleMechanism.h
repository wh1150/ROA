// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleMechanism.generated.h"

class USkeletalMeshComponent;

namespace Ter::MuleRig
{
	/** Transfer the displayed jump hinges into the next procedural solve. */
	void SeedJumpLegs(URigHierarchy& Hierarchy, const USkeletalMeshComponent& Mesh);
	/** Rest-pose toe tip (Leg_*_Lower01 tail) in Control Rig global space, FL/FR/BL/BR order. */
	TERENEMY_API FVector GetToeTipRest(int32 FootIndex);
	/** Lowest point on the reviewed hind shoe along the rig-space floor normal. */
	TERENEMY_API double GetBulldozerRearSoleHeight(int32 Side, const FTransform& Shoe, const FVector& Up);
	/** Shared front stomp targets, used by the gait and the impact footprint. */
	TERENEMY_API FVector GetStompToeTip(int32 FrontFootIndex);
	/** Front-bar contacts for the independent bulldozer attack. */
	TERENEMY_API FVector GetBulldozerToeTip(int32 FrontFootIndex);
	/** Front shoulder wheel centers/axles measured from the reviewed mesh, in rig reference space. */
	TERENEMY_API FVector GetFrontShoulderPivotRest(int32 FrontFootIndex);
	TERENEMY_API FVector GetFrontShoulderAxisRest(int32 FrontFootIndex);
	/** Independent housing roll bearing above the shoulder linkage. */
	TERENEMY_API FVector GetFrontHousingPivotRest(int32 FrontFootIndex);
	TERENEMY_API FVector GetFrontHousingAxisRest(int32 FrontFootIndex);
	/** Steering link's bearing inside the pitch base. */
	TERENEMY_API FVector GetFrontSteeringPivotRest(int32 FrontFootIndex);
	TERENEMY_API FVector GetFrontSteeringAxisRest(int32 FrontFootIndex);
	/** Cut at Lower05, carried by the surviving Lower08 segment. */
	TERENEMY_API FVector GetStumpContactRest(int32 FootIndex);
}

/** Persistent state for a passive hinge, in its moving parent's frame. */
USTRUCT()
struct FTerMuleLooseHingeState
{
	GENERATED_BODY()
	UPROPERTY() double Angle = 0.0;
	UPROPERTY() double Speed = 0.0;
	UPROPERTY() FVector PreviousAnchor = FVector::ZeroVector;
	UPROPERTY() FVector PreviousVelocity = FVector::ZeroVector;
	UPROPERTY() bool bInitialized = false;
};

/** Local powered-joint solution, retained across ControlRigComponent's per-frame bone reset. */
USTRUCT()
struct FTerMuleLegPoseState
{
	GENERATED_BODY()
	UPROPERTY() FQuat UpperRotation = FQuat::Identity;
	UPROPERTY() FQuat SteeringRotation = FQuat::Identity;
	UPROPERTY() FQuat MidRotation = FQuat::Identity;
	UPROPERTY() FQuat KneeRotation = FQuat::Identity;
	UPROPERTY() double AnkleOffset = 0.0;
	UPROPERTY() double ShinOffset = 0.0;
	UPROPERTY() double PassiveAnkleAngle = 0.0;
	UPROPERTY() FVector4 ReturnAngles = FVector4(0, 0, 0, 0);
	UPROPERTY() FVector ComboTipWorld = FVector::ZeroVector;
	UPROPERTY() FVector SweepAnchorWorld = FVector::ZeroVector;
	UPROPERTY() bool bHasSweepAnchor = false;
	UPROPERTY() bool bDrivingSweepArm = false;
	/** Difference between the rendered FK toe and its control target per unit of attack weight. */
	UPROPERTY() FVector BulldozerToeOffset = FVector::ZeroVector;
	UPROPERTY() FVector BulldozerWrist = FVector::ZeroVector;
	/** The tread point that grips the floor as the chassis starts driving forward. */
	UPROPERTY() FVector RearDriveLocal = FVector::ZeroVector;
	UPROPERTY() FVector RearDriveWorld = FVector::ZeroVector;
	UPROPERTY() bool bRearDrivePlant = false;
	UPROPERTY() FQuat RearSlideStartRotation = FQuat::Identity;
	UPROPERTY() double ReturnAnkleOffset = 0.0;
	UPROPERTY() double ReturnShinOffset = 0.0;
	UPROPERTY() double FrontBarWeight = 0.0;
	UPROPERTY() double FrontLiftWeight = 0.0;
	UPROPERTY() double FrontPlantHeight = 0.0;
	UPROPERTY() FVector ReleaseToeWorld = FVector::ZeroVector;
	UPROPERTY() double RecoveryStep = -1.0;
	UPROPERTY() FVector4 RecoveryEndAngles = FVector4(0, 0, 0, 0);
	UPROPERTY() double RearSlideWeight = 0.0;
	UPROPERTY() bool bRearSlideReturning = false;
	UPROPERTY() bool bInitialized = false;
	UPROPERTY() bool bBroken = false;
	UPROPERTY() bool bFootTips = false;
};

/**
 * Solves the MULE's imported Blender mechanism in Control Rig global space.
 *
 * Body and lower-leg links are deliberately solved as local-X hinges. Front
 * shoulder linkage and housing use separate measured bearings; Lower00 bends
 * only around the cylinder axle. Rear steering retains its yaw/neck-roll solve.
 * The four optional target transforms are normally supplied by
 * a gait node; disabling bUseLocomotorTargets uses CTRL_Foot_*.
 *
 * With bTargetsAreFootTips the targets are toe tips (Lower01 tail): the foot
 * hinges are posed first (fold, landing compression, upright shin), then the
 * leg is solved with the toe tip as the effector, repeated over a few passes.
 */
USTRUCT(meta = (DisplayName = "MULE Mechanism Solver", Category = "Ter|MULE", NodeColor = "0.08 0.38 0.62"))
struct TERENEMY_API FRigUnit_MuleMechanism : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_MuleMechanism();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** Use transforms supplied by Locomotor instead of the editable foot controls. */
	UPROPERTY(meta = (Input))
	bool bUseLocomotorTargets;

	/** Front-left ankle target in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FTransform FootTargetFL;

	/** Front-right ankle target in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FTransform FootTargetFR;

	/** Back-left ankle target in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FTransform FootTargetBL;

	/** Back-right ankle target in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FTransform FootTargetBR;

	/** Treat the four foot targets as toe tips instead of ankles (Lower08 head). */
	UPROPERTY(meta = (Input))
	bool bTargetsAreFootTips;
	/** FL/FR/BL/BR bits: use the surviving stump instead of the missing toe chain. */
	UPROPERTY(meta = (Input))
	int32 BrokenLegMask = 0;

	/** Weight of the moving stump support pose; idle preserves its planted contact. */
	UPROPERTY(meta = (Input))
	double BrokenSupportAlpha = 0.0;
	/** Front legs prefer a transverse, horizontal bar instead of the walking support pose. */
	UPROPERTY(meta = (Input))
	double FrontBarPose = 0.0;
	/** Toe-off to crest progress; negative while the loaded arms brace a bulldozer pullback. */
	UPROPERTY(meta = (Input)) double FrontBarLiftPose = 0.0;
	/** Z of CarrierBulldozerPose. The airborne stroke runs from -2 at push-off to -3 at contact. */
	UPROPERTY(meta = (Input)) double BulldozerPosePhase = -1.0;
	/** Negative outside recovery; 0..1 places right foot, left foot, then stands on both contacts. */
	UPROPERTY(meta = (Input)) double FrontRecoveryProgress = -1.0;
	/** Authored prone slide on both hind legs; decreases as they replant for standing. */
	UPROPERTY(meta = (Input)) double RearSlidePose = 0.0;
	/** Seconds into the stomp combo. Drives the embedded right arm's physical hinges. */
	UPROPERTY(meta = (Input)) double ComboStompTime = -1.0;
	/** Blend from the last solved toe to the incoming terrain-adapted target when a combo is interrupted. */
	UPROPERTY(meta = (Input)) double ComboLandingProgress = 1.0;
	/** Gait stomp input. Values at or below -1 encode the stationary heavy plant leg clock. */
	UPROPERTY(meta = (Input)) double StompClosure = 0.0;
	/** The jump brace drives the powered pitch hinges against planted soles. */
	UPROPERTY(meta = (Input)) double LeapTuck = -1.0;
	/** Seconds into the stomp, airborne left sweep and hull landing. */
	UPROPERTY(meta = (Input)) double SweepTime = -1.0;
	/** Component-space toe offset. Signed height selects left (+) or right (-). */
	UPROPERTY(meta = (Input)) FVector RearKickOffset = FVector::ZeroVector;

	/** Resting legs may extend the ankle instead of retaining an upright shin. */
	UPROPERTY(meta = (Input))
	double WakeProgress = 1.0;


	/** FL, FR, BL, BR foot shape in toe-tip mode: -1 extended, 0 rest, +1 folded. */
	UPROPERTY(meta = (Input))
	TArray<double> FootFolds;

	/** FL, FR, BL, BR weight keeping brk_Leg_*_Lower03 (shin) at its rest direction in toe-tip mode. */
	UPROPERTY(meta = (Input))
	TArray<double> ShinUprightWeights;

	/** FL, FR, BL, BR landing compression of Leg_*_Lower08 in toe-tip mode, 0..1. */
	UPROPERTY(meta = (Input))
	TArray<double> AnkleCompressions;

	/** Lower04 rotation at FootFold = 1 in degrees; Lower05 and brk_Lower03 take half each. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "60.0"))
	double FootFoldAngle;

	/** Lower08 rotation at AnkleCompression = 1 in degrees, before its rotation limit. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "30.0"))
	double AnkleCompressionAngle;

	/** Most brk_Leg_*_Lower03 may rotate to keep the shin upright, in degrees; beyond it the shin tilts. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "180.0"))
	double MaxShinCorrection;

	/** Solve the two planar body loops, head pivot, and Body_004 link. */
	UPROPERTY(meta = (Input))
	bool bSolveBody;

	/** Solve all four constrained leg chains and their mechanical linkages. */
	UPROPERTY(meta = (Input))
	bool bSolveLegs;

	/** Solve both Wire010 and Wire011 pairs with fixed-end FABRIK. */
	UPROPERTY(meta = (Input))
	bool bSolveWires;

	/** Maximum CCD/FABRIK iterations for each independent chain. */
	UPROPERTY(meta = (Input, ClampMin = "1", ClampMax = "64"))
	int32 Iterations;

	/** Component-space positional tolerance in centimeters. */
	UPROPERTY(meta = (Input, ClampMin = "0.001"))
	double Precision;

	/** Largest remaining ankle (or toe-tip) target error across the four legs, in centimeters. */
	UPROPERTY(meta = (Output))
	double MaxLegError;

	/** Largest remaining closure error across the two body loops, in centimeters. */
	UPROPERTY(meta = (Output))
	double MaxBodyLoopError;

	/** Largest remaining endpoint error across the four fixed-end wire chains. */
	UPROPERTY(meta = (Output))
	double MaxWireError;

	/** True when every required imported hierarchy element was found. */
	UPROPERTY(meta = (Output))
	bool bValid;

	/** Hierarchy element indices of every bone/control the solver touches (fixed slot layout in the .cpp),
	 * resolved only when the hierarchy topology version changes; INDEX_NONE marks a missing element. */
	UPROPERTY()
	TArray<int32> ElementIndices;

	/** Element-existence results, re-checked only when the hierarchy topology version changes. */
	UPROPERTY()
	int32 CheckedTopologyVersion = 0;

	UPROPERTY()
	bool bTopologyChecked = false;

	UPROPERTY()
	bool bBodyAndHingesFound = false;

	/** Bit per wire (Wire010 L/R, Wire011 L/R) whose bones all exist. */
	UPROPERTY()
	int32 WireFoundMask = 0;

	/** Bit per leg (FL, FR, BL, BR) whose IK bones (Upper, Mid, Lower00, Lower08) exist. */
	UPROPERTY()
	int32 LegIKFoundMask = 0;

	/** Bit per leg whose linkage bones (Lower02/13/06/15/11/09/10/14, MCH_10_rail) exist. */
	UPROPERTY()
	int32 LegLinksFoundMask = 0;

	UPROPERTY()
	bool bHeadControlFound = false;

	/** Bit per leg (FL 1, FR 2, BL 4, BR 8) whose CTRL_Foot_* control exists. */
	UPROPERTY()
	int32 FootControlMask = 0;

	UPROPERTY() FTerMuleLooseHingeState LooseAnkle;
	UPROPERTY() FTerMuleLooseHingeState LooseCylinder;
	UPROPERTY() bool bDrivingJumpExtension = false;
	UPROPERTY() TArray<FTerMuleLegPoseState> LegPoses;
};

