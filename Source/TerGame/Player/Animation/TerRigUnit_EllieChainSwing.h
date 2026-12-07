// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/KismetMathLibrary.h"
#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_EllieChainSwing.generated.h"

class URigHierarchy;

/**
 * Cached rest geometry and per-bone world-space spring state for FRigUnit_EllieChainSwing.
 */
USTRUCT()
struct TERGAME_API FEllieChainSwingWorkData
{
	GENERATED_BODY()

	/** Rebuilds cached chain indices and rest geometry when hierarchy topology, inputs, or initial poses change. */
	bool Update(
		const URigHierarchy* Hierarchy,
		FName StartBone,
		FName EndBone,
		bool bUseBustSphere,
		FName BustBone,
		bool bUseThighCapsules,
		FName LeftThighBone,
		FName LeftCalfBone,
		FName RightThighBone,
		FName RightCalfBone);

	UPROPERTY()
	TArray<int32> BoneIndices;

	UPROPERTY()
	TArray<FVector> TipOffsets;

	UPROPERTY()
	TArray<double> TipLengths;

	UPROPERTY()
	TArray<FVector> RestEndsLocal;

	UPROPERTY()
	TArray<FTransform> InitialTransforms;

	UPROPERTY()
	FTransform CachedParentInitial = FTransform::Identity;

	UPROPERTY()
	int32 ParentIndex = INDEX_NONE;

	UPROPERTY()
	int32 BustBoneIndex = INDEX_NONE;

	UPROPERTY()
	int32 LeftThighIndex = INDEX_NONE;

	UPROPERTY()
	int32 LeftCalfIndex = INDEX_NONE;

	UPROPERTY()
	int32 RightThighIndex = INDEX_NONE;

	UPROPERTY()
	int32 RightCalfIndex = INDEX_NONE;

	UPROPERTY()
	FVector LeftRestCapALocal = FVector::ZeroVector;

	UPROPERTY()
	FVector LeftRestCapBLocal = FVector::ZeroVector;

	UPROPERTY()
	FVector RightRestCapALocal = FVector::ZeroVector;

	UPROPERTY()
	FVector RightRestCapBLocal = FVector::ZeroVector;

	UPROPERTY()
	TArray<FVector> SimulatedResults;

	UPROPERTY()
	TArray<FVectorSpringState> SpringStates;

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
	FName CachedBustBone;

	UPROPERTY()
	FName CachedLeftThighBone;

	UPROPERTY()
	FName CachedLeftCalfBone;

	UPROPERTY()
	FName CachedRightThighBone;

	UPROPERTY()
	FName CachedRightCalfBone;

	UPROPERTY()
	bool bCachedUseBustSphere = false;

	UPROPERTY()
	bool bCachedUseThighCapsules = false;
};

/**
 * World-space spring inertia swing with arm-plane, bust-sphere, and tapered thigh-capsule collisions
 * for Ellie's chest and skirt secondary cloth chains (1:1 port of EllieClothGraphs.py inertia graph).
 */
USTRUCT(meta = (DisplayName = "Ellie Chain Swing", Category = "Ter|Ellie", NodeColor = "0.25 0.55 0.85"))
struct TERGAME_API FRigUnit_EllieChainSwing : public FRigUnit_HighlevelBaseMutable
{
	GENERATED_BODY()

	FRigUnit_EllieChainSwing();

	RIGVM_METHOD()
	virtual void Execute() override;

	/** First bone of the chain (child of the carrying body bone). */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName StartBone;

	/** Last bone of the chain (descendant of StartBone). */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName EndBone;

	/** World-space spring frequency in Hz (SpringInterpVectorV2 Strength). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float Strength;

	/** Spring critical damping ratio. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float CriticalDamping;

	/** Target velocity feed-through (0..1). */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	float TargetVelocityAmount;

	/** Pre-collision swing angle clamp in degrees. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "180.0"))
	float MaxSwingDeg;

	/** Extra world-space Z acceleration/force fed into SpringInterpVectorV2. */
	UPROPERTY(meta = (Input))
	float GravityZ;

	/** Clamp bone tip outward displacement along OutAxisLocal relative to the rest end. */
	UPROPERTY(meta = (Input))
	bool bUseArmPlane;

	/** Lateral outward axis in the chain parent's local space. */
	UPROPERTY(meta = (Input))
	FVector OutAxisLocal;

	/** Maximum allowed outward displacement along OutAxisLocal in cm. */
	UPROPERTY(meta = (Input))
	float MaxOutCm;

	/** Push bone end outside a bust sphere carried by BustBone (relative to rest depth). */
	UPROPERTY(meta = (Input))
	bool bUseBustSphere;

	/** Body bone carrying the bust collision sphere. */
	UPROPERTY(meta = (Input, CustomWidget = "BoneName"))
	FName BustBone;

	/** Bust sphere center in BustBone's local space. */
	UPROPERTY(meta = (Input))
	FVector BustCenterLocal;

	/** Bust sphere base radius in cm. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float BustRadius;

	/** Additional margin added to BustRadius in cm. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float BustMarginCm;

	/** Push bone end outside both tapered thigh capsules (relative to rest depth). */
	UPROPERTY(meta = (Input))
	bool bUseThighCapsules;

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

	/** Maximum thigh capsule radius in cm (for u <= ThighRadiusU0). */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float ThighRadiusMax;

	/** Normalized segment parameter u where thigh tapering begins. */
	UPROPERTY(meta = (Input, ClampMin = "0.0", ClampMax = "1.0"))
	float ThighRadiusU0;

	/** Radius reduction per unit u above ThighRadiusU0 in cm. */
	UPROPERTY(meta = (Input))
	float ThighRadiusSlope;

	/** Additional margin added to thigh capsule radius in cm. */
	UPROPERTY(meta = (Input, ClampMin = "0.0"))
	float SkirtMarginCm;

	/** Number of collision projection + length renormalization passes per bone. */
	UPROPERTY(meta = (Input, ClampMin = "0", ClampMax = "8"))
	int32 CollisionPasses;

	UPROPERTY()
	FEllieChainSwingWorkData WorkData;
};
