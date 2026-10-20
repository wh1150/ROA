// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleChainDynamics.generated.h"

class URigHierarchy;

/**
 * Bone chain topology and rest data cached across rig evaluations. Rebuilt only when the hierarchy
 * topology version, the chain inputs, or a chain bone's initial transform change (e.g. a construction
 * event moving a bone), so evaluation does not walk parents or re-derive rest lengths and aim axes
 * every frame.
 */
USTRUCT()
struct TERENEMY_API FMuleChainCache
{
	GENERATED_BODY()

	/** Rebuilds when stale; returns true when the chain (and optional tip space) exists. */
	bool Update(const URigHierarchy* Hierarchy, FName StartBone, FName EndBone, const FVector& TipRestPosition, FName TipSpace);

	/** Hierarchy element indices from the start bone to the end bone. */
	UPROPERTY()
	TArray<int32> BoneIndices;

	/** Rest distance from each bone's head to the next head (or the tip for the last bone). */
	UPROPERTY()
	TArray<double> RestLengths;

	/** Each bone's rest direction toward its child (or the tip), in the bone's local space. */
	UPROPERTY()
	TArray<FVector> AimAxes;

	/** Initial global transform of each chain bone the rest data was derived from. */
	UPROPERTY()
	TArray<FTransform> InitialTransforms;

	/** Element index of the tip space bone, or INDEX_NONE when none was asked for or found. */
	UPROPERTY()
	int32 TipSpaceIndex = INDEX_NONE;

	UPROPERTY()
	bool bValid = false;

	UPROPERTY()
	bool bBuilt = false;

	UPROPERTY()
	int32 TopologyVersion = 0;

	UPROPERTY()
	FName CachedStartBone;

	UPROPERTY()
	FName CachedEndBone;

	UPROPERTY()
	FName CachedTipSpace;

	UPROPERTY()
	FVector CachedTipRestPosition = FVector::ZeroVector;
};

/**
 * Inertial secondary motion for a MULE bone chain (head spring, cables).
 *
 * The chain's joints plus its tip are simulated as Verlet points in world
 * space, so body and actor motion makes them lag, overshoot, and settle. The
 * root follows the incoming pose; the tip is either free (springy antenna) or
 * pinned to a point carried by TipSpace (cable). Each point is pulled toward a
 * blend (PoseMatch) of the incoming pose and its shape relative to the
 * simulated parent, segment lengths
 * are kept within MaxStretch, and the bones are re-aimed along the result.
 */
USTRUCT(meta = (DisplayName = "MULE Chain Dynamics", Category = "Ter|MULE", NodeColor = "0.55 0.30 0.10"))
struct TERENEMY_API FRigUnit_MuleChainDynamics : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_MuleChainDynamics();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** First bone of the chain; its head follows the incoming pose. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName StartBone;

	/** Last bone of the chain (a descendant of StartBone). */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName EndBone;

	/** Rest-pose tail of EndBone in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FVector TipRestPosition;

	/** Pin the tip to TipRestPosition carried by TipSpace (cables). Otherwise the tip is free. */
	UPROPERTY(meta = (Input))
	bool bPinTip;

	/** Bone carrying the pinned tip. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName TipSpace;

	/** Pull (1/s^2) of each point toward the incoming shape relative to its simulated parent, at the root. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double Stiffness;

	/** Where each point is pulled: 0 = the incoming shape relative to its simulated parent (bends like a whip,
	 * slow to settle), 1 = straight to the incoming pose (each point springs back on its own). */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double PoseMatch;

	/** Stiffness multiplier at the tip; points in between are interpolated. Below 1 gives a whippier tip. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double TipStiffnessScale;

	/** Velocity damping per second. Lower values bounce longer. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double Damping;

	/** Multiplier on world gravity (980 cm/s^2 down). */
	UPROPERTY(meta = (Input))
	double GravityScale;

	/** How strongly segment lengths are restored each iteration, 0..1. Below 1 lets the chain stretch elastically. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double LengthStiffness;

	/** Hard limit on segment stretch/compression as a ratio of rest length (1 = inextensible). */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double MaxStretch;

	/** Blend between the incoming pose (0) and the simulation (1). At 0 the node sleeps (no simulation,
	 * bones untouched) and restarts from the incoming pose when raised again, so ramping up does not pop. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double Alpha;

	/** Constraint iterations per substep. */
	UPROPERTY(meta = (Input, ClampMin = "1", ClampMax = "32"))
	int32 Iterations;

	/** Restart from the incoming pose. */
	UPROPERTY(meta = (Input))
	bool bReset;

	/** Distance in centimeters between the simulated and incoming tip. */
	UPROPERTY(meta = (Output))
	double TipOffset;

	/** True when the chain and tip space were found. */
	UPROPERTY(meta = (Output))
	bool bValid;

	UPROPERTY()
	TArray<FVector> Positions;

	UPROPERTY()
	TArray<FVector> PreviousPositions;

	UPROPERTY()
	TArray<FVector> PreviousTargets;

	UPROPERTY()
	FMuleChainCache ChainCache;

	/** Scratch buffers reused across evaluations. */
	UPROPERTY()
	TArray<FVector> Targets;

	UPROPERTY()
	TArray<FVector> StepTargets;

	UPROPERTY()
	TArray<FVector> FinalPoints;
};

/**
 * Springy secondary motion for an arched chain (the MULE head spring) that never ripples.
 *
 * Only the tip is simulated (a damped mass-spring in world space, so body motion makes it lag and
 * bounce). Its deflection from the incoming tip is turned into three whole-chain modes: a scale on
 * every joint's rest bend within the arc's plane (the arch flattens or curls but stays convex), an
 * equal sideways bend at every joint, and an equal stretch of every segment. Each mode is clamped to
 * its range and the tip is held at that limit.
 */
USTRUCT(meta = (DisplayName = "MULE Spring Bend", Category = "Ter|MULE", NodeColor = "0.55 0.30 0.10"))
struct TERENEMY_API FRigUnit_MuleSpringBend : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_MuleSpringBend();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** First bone of the chain; its head and direction follow the incoming pose (clamped base). */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName StartBone;

	/** Last bone of the chain (a descendant of StartBone). */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName EndBone;

	/** Rest-pose tail of EndBone in Control Rig global space. */
	UPROPERTY(meta = (Input))
	FVector TipRestPosition;

	/** Natural frequency of the tip in Hz. */
	UPROPERTY(meta = (Input, ClampMin = "0.05"))
	double Frequency;

	/** Damping ratio of the tip; lower bounces longer (1 = no overshoot). */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "2.0"))
	double DampingRatio;

	/** Multiplier on world gravity (980 cm/s^2 down) acting on the tip. */
	UPROPERTY(meta = (Input))
	double GravityScale;

	/** Smallest allowed scale of the rest arch bend (above 0 keeps the arch convex). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	double MinCurvatureScale;

	/** Largest allowed scale of the rest arch bend. */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double MaxCurvatureScale;

	/** Largest total sideways bend over the chain, in degrees. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "180.0"))
	double MaxSideBend;

	/** Largest stretch/compression of every segment as a ratio of its length (1 = rigid length). */
	UPROPERTY(meta = (Input, ClampMin = "1.0"))
	double MaxStretch;

	/** Blend between the incoming pose (0) and the simulation (1). At 0 the node sleeps (no simulation,
	 * bones untouched) and restarts from the incoming pose when raised again, so ramping up does not pop. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	double Alpha;

	/** Restart from the incoming pose. */
	UPROPERTY(meta = (Input))
	bool bReset;

	/** Current arch bend scale (1 = rest). */
	UPROPERTY(meta = (Output))
	double CurvatureScale;

	/** Current total sideways bend in degrees. */
	UPROPERTY(meta = (Output))
	double SideBend;

	/** Current segment length ratio (1 = rest). */
	UPROPERTY(meta = (Output))
	double Stretch;

	/** True when the chain was found. */
	UPROPERTY(meta = (Output))
	bool bValid;

	UPROPERTY()
	FVector TipPosition;

	UPROPERTY()
	FVector TipVelocity;

	UPROPERTY()
	FVector PreviousTarget;

	UPROPERTY()
	bool bInitialized;

	/** Last frame's arch bend scale, the starting guess for this frame's search. */
	UPROPERTY()
	double PreviousScale;

	UPROPERTY()
	FMuleChainCache ChainCache;

	/** Scratch buffers reused across evaluations. */
	UPROPERTY()
	TArray<FVector> Anim;

	UPROPERTY()
	TArray<FVector> Directions;

	UPROPERTY()
	TArray<double> Lengths;

	UPROPERTY()
	TArray<double> CumulativeBend;

	UPROPERTY()
	TArray<FVector> Shape;
};
