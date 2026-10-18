// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleMechanism.generated.h"

namespace Ter::MuleRig
{
	/** Rest-pose toe tip (Leg_*_Lower01 tail) in Control Rig global space, FL/FR/BL/BR order. */
	TERENEMY_API FVector GetToeTipRest(int32 FootIndex);
}

/**
 * Solves the MULE's imported Blender mechanism in Control Rig global space.
 *
 * Body and lower-leg links are deliberately solved as local-X hinges. Upper
 * leg bones remain ball joints, while Mid bones preserve only their local-Y
 * axial twist. The four optional target transforms are normally supplied by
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
};

