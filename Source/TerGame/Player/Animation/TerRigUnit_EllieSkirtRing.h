// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_EllieSkirtRing.generated.h"

class URigHierarchy;

/**
 * Cached ring layout for FRigUnit_EllieSkirtRing (2026-12-08). Chains are ordered by the rest azimuth of their first
 * bone around the centroid of the first bones (component XY). Point (c, L): L = 0 the head of chain c's first bone (never
 * moved), L = 1..NB the end of bone L-1 (= next head, the last one head + rot * tip offset).
 */
USTRUCT()
struct TERGAME_API FEllieSkirtRingWorkData
{
	GENERATED_BODY()

	bool Update(
		const URigHierarchy* Hierarchy,
		const TArrayView<const FName>& StartBones,
		const TArrayView<const FName>& EndBones,
		FName LeftThighBone,
		FName LeftCalfBone,
		FName RightThighBone,
		FName RightCalfBone,
		float ThighRadiusMax,
		float ThighRadiusU0,
		float ThighRadiusSlope,
		float SkirtMarginCm);

	/** NumChains * NumBones hierarchy indices, chain-major, in ring order. */
	UPROPERTY()
	TArray<int32> BoneIndices;

	/** Per chain: the last bone's local tip offset. */
	UPROPERTY()
	TArray<FVector> LastTipOffsets;

	/** NumChains * NumBones segment lengths (head -> end). */
	UPROPERTY()
	TArray<double> SegmentLengths;

	/** NumChains * NumBones: rest bone direction in its parent bone's initial frame (the cone axis). */
	UPROPERTY()
	TArray<FVector> RestDirsInParent;

	/** NumChains * NumBones: rest bone direction in the waist bone's initial frame (the waist cone axis). */
	UPROPERTY()
	TArray<FVector> RestDirsInWaist;

	/** (pair, level 1..NB, t index, side) allowed rest depth in cm (rest points in the rest capsules, margin included). */
	UPROPERTY()
	TArray<double> Allowed;

	UPROPERTY()
	int32 NumChains = 0;

	UPROPERTY()
	int32 NumBones = 0;

	UPROPERTY()
	int32 WaistParentIndex = INDEX_NONE;

	UPROPERTY()
	TArray<int32> CapsuleIndices;

	UPROPERTY()
	bool bValid = false;

	UPROPERTY()
	bool bBuilt = false;

	UPROPERTY()
	int32 TopologyVersion = 0;

	UPROPERTY()
	TArray<FName> CachedStartBones;

	UPROPERTY()
	TArray<FName> CachedEndBones;

	UPROPERTY()
	TArray<FName> CachedCapsuleBones;

	UPROPERTY()
	TArray<float> CachedParams;

	UPROPERTY()
	FTransform CachedWaistInitial = FTransform::Identity;
};

/**
 * Ring-coupled thigh collision for Ellie's radial skirt chains. Runs once after the per-chain FRigUnit_EllieChainSwing
 * nodes (spring + swing clamp, their own capsule push off). The per-chain end push let neighbouring rows slide to opposite
 * sides of a thigh (v107: ends 30 cm apart, rest 13, midpoint 9 cm inside the thigh while both ends were outside), so
 * here every sample between neighbouring rows (t 0 / .25 / .5 / .75 per level) that is inside a tapered thigh capsule
 * pushes BOTH row points along the sample's capsule normal (position-based, weights (1-t, t) / ((1-t)^2 + t^2)); after
 * each iteration the bone lengths are re-imposed from the fixed first head down, each bone direction clamped to a cone
 * of MaxBoneAngleDeg around its rest direction carried by its (solved) parent (bones 01+ only) and then to a cone of
 * MaxWaistAngleDeg around its rest direction carried by the waist bone (every bone; the first bone gets only this one, so the
 * hem can still swing far while the lower bones cannot fold back on themselves, 2026-12-08 v109). Allowed depth = what the rest points
 * already have in the rest capsules (constant). Stateless: the springs never see the solve.
 */
USTRUCT(meta = (DisplayName = "Ellie Skirt Ring Collision", Category = "Ter|Ellie", NodeColor = "0.85 0.45 0.25"))
struct TERGAME_API FRigUnit_EllieSkirtRing : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_EllieSkirtRing();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** First bone of every skirt chain (same parent, same bone count; at least 3 chains). */
	UPROPERTY(meta = (Input))
	TArray<FName> StartBones;

	/** Last bone of every skirt chain, matched by index with StartBones. */
	UPROPERTY(meta = (Input))
	TArray<FName> EndBones;

	/** Left thigh capsule start bone. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName LeftThighBone;

	/** Left thigh capsule end bone. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName LeftCalfBone;

	/** Right thigh capsule start bone. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName RightThighBone;

	/** Right thigh capsule end bone. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName RightCalfBone;

	/** Thigh capsule radius in cm for u <= ThighRadiusU0. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float ThighRadiusMax;

	/** Normalized thigh segment parameter u where the radius starts tapering. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	float ThighRadiusU0;

	/** Radius reduction per unit u above ThighRadiusU0 in cm. */
	UPROPERTY(meta = (Input))
	float ThighRadiusSlope;

	/** Extra clearance in cm added to the capsule radius. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float SkirtMarginCm;

	/** Projection + length rounds per frame (0 = off). */
	UPROPERTY(meta = (Input, ClampMin = "0", ClampMax = "16"))
	int32 Iterations;

	/** Cone half angle (deg) of each bone after the first around its rest direction in its parent's frame. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "180.0"))
	float MaxBoneAngleDeg;

	/** Cone half angle (deg) of every bone around its rest direction in the waist bone's frame. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "180.0"))
	float MaxWaistAngleDeg;

	/** Largest remaining sample penetration (cm) after the solve, for debugging. */
	UPROPERTY(meta = (Output))
	float ResidualCm;

	UPROPERTY()
	FEllieSkirtRingWorkData WorkData;
};
