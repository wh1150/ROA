// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Animation/TerRigUnit_EllieChainSwing.h"

#include "RigVMFunctions/Math/RigVMMathLibrary.h"
#include "Rigs/RigHierarchy.h"
#include "Units/RigUnitContext.h"

namespace Ter::EllieChainSwingPrivate
{
	static bool BuildBoneChain(
		const URigHierarchy* Hierarchy,
		const FName StartBone,
		const FName EndBone,
		TArray<int32>& OutIndices)
	{
		OutIndices.Reset();
		const FRigElementKey StartKey(StartBone, ERigElementType::Bone);
		FRigElementKey Key(EndBone, ERigElementType::Bone);
		while (Key.IsValid())
		{
			const int32 Index = Hierarchy->GetIndex(Key);
			if (Index == INDEX_NONE)
			{
				return false;
			}
			OutIndices.Insert(Index, 0);
			if (Key == StartKey)
			{
				return OutIndices.Num() >= 2;
			}
			Key = Hierarchy->GetFirstParent(Key);
		}
		return false;
	}

	static void ComputeCapsulePenetration(
		const FVector& EndPos,
		const FVector& CapA,
		const FVector& CapB,
		const double RadiusMax,
		const double RadiusU0,
		const double RadiusSlope,
		const double Margin,
		FVector& OutDelta,
		double& OutDeltaLen,
		double& OutDepth)
	{
		const FVector AB = CapB - CapA;
		const double Den = FMath::Max(FVector::DotProduct(AB, AB), 1.0e-6);
		const double U = FMath::Clamp(FVector::DotProduct(EndPos - CapA, AB) / Den, 0.0, 1.0);
		const FVector Closest = CapA + AB * U;
		OutDelta = EndPos - Closest;
		OutDeltaLen = OutDelta.Size();
		const double Radius = RadiusMax - FMath::Max(0.0, U - RadiusU0) * RadiusSlope + Margin;
		OutDepth = Radius - OutDeltaLen;
	}
}

bool FEllieChainSwingWorkData::Update(
	const URigHierarchy* Hierarchy,
	const FName StartBone,
	const FName EndBone,
	const bool bUseBustSphere,
	const FName BustBone,
	const bool bUseThighCapsules,
	const FName LeftThighBone,
	const FName LeftCalfBone,
	const FName RightThighBone,
	const FName RightCalfBone)
{
	using namespace Ter::EllieChainSwingPrivate;

	const int32 Topology = static_cast<int32>(Hierarchy->GetTopologyVersion());
	if (bBuilt
		&& Topology == TopologyVersion
		&& StartBone == CachedStartBone
		&& EndBone == CachedEndBone
		&& bUseBustSphere == bCachedUseBustSphere
		&& BustBone == CachedBustBone
		&& bUseThighCapsules == bCachedUseThighCapsules
		&& LeftThighBone == CachedLeftThighBone
		&& LeftCalfBone == CachedLeftCalfBone
		&& RightThighBone == CachedRightThighBone
		&& RightCalfBone == CachedRightCalfBone)
	{
		bool bInitialPoseUnchanged = bValid && ParentIndex != INDEX_NONE
			&& Hierarchy->GetGlobalTransformByIndex(ParentIndex, true).Equals(CachedParentInitial, 0.0);
		for (int32 Index = 0; bInitialPoseUnchanged && Index < BoneIndices.Num(); ++Index)
		{
			bInitialPoseUnchanged = Hierarchy->GetGlobalTransformByIndex(BoneIndices[Index], true)
				.Equals(InitialTransforms[Index], 0.0);
		}
		if (bInitialPoseUnchanged)
		{
			return bValid;
		}
	}

	bBuilt = true;
	bValid = false;
	TopologyVersion = Topology;
	CachedStartBone = StartBone;
	CachedEndBone = EndBone;
	bCachedUseBustSphere = bUseBustSphere;
	CachedBustBone = BustBone;
	bCachedUseThighCapsules = bUseThighCapsules;
	CachedLeftThighBone = LeftThighBone;
	CachedLeftCalfBone = LeftCalfBone;
	CachedRightThighBone = RightThighBone;
	CachedRightCalfBone = RightCalfBone;

	BoneIndices.Reset();
	TipOffsets.Reset();
	TipLengths.Reset();
	RestEndsLocal.Reset();
	InitialTransforms.Reset();
	CachedParentInitial = FTransform::Identity;
	ParentIndex = INDEX_NONE;
	BustBoneIndex = INDEX_NONE;
	LeftThighIndex = INDEX_NONE;
	LeftCalfIndex = INDEX_NONE;
	RightThighIndex = INDEX_NONE;
	RightCalfIndex = INDEX_NONE;
	LeftRestCapALocal = FVector::ZeroVector;
	LeftRestCapBLocal = FVector::ZeroVector;
	RightRestCapALocal = FVector::ZeroVector;
	RightRestCapBLocal = FVector::ZeroVector;
	SimulatedResults.Reset();
	SpringStates.Reset();

	if (!BuildBoneChain(Hierarchy, StartBone, EndBone, BoneIndices))
	{
		return false;
	}

	const FRigElementKey ParentKey = Hierarchy->GetFirstParent(FRigElementKey(StartBone, ERigElementType::Bone));
	ParentIndex = ParentKey.IsValid() ? Hierarchy->GetIndex(ParentKey) : INDEX_NONE;
	if (ParentIndex == INDEX_NONE)
	{
		return false;
	}

	if (bUseBustSphere)
	{
		BustBoneIndex = Hierarchy->GetIndex(FRigElementKey(BustBone, ERigElementType::Bone));
		if (BustBoneIndex == INDEX_NONE)
		{
			return false;
		}
	}

	if (bUseThighCapsules)
	{
		LeftThighIndex = Hierarchy->GetIndex(FRigElementKey(LeftThighBone, ERigElementType::Bone));
		LeftCalfIndex = Hierarchy->GetIndex(FRigElementKey(LeftCalfBone, ERigElementType::Bone));
		RightThighIndex = Hierarchy->GetIndex(FRigElementKey(RightThighBone, ERigElementType::Bone));
		RightCalfIndex = Hierarchy->GetIndex(FRigElementKey(RightCalfBone, ERigElementType::Bone));
		if (LeftThighIndex == INDEX_NONE || LeftCalfIndex == INDEX_NONE
			|| RightThighIndex == INDEX_NONE || RightCalfIndex == INDEX_NONE)
		{
			return false;
		}
	}

	CachedParentInitial = Hierarchy->GetGlobalTransformByIndex(ParentIndex, true);
	const int32 BoneCount = BoneIndices.Num();
	InitialTransforms.SetNum(BoneCount);
	TipOffsets.SetNum(BoneCount);
	TipLengths.SetNum(BoneCount);
	RestEndsLocal.SetNum(BoneCount);

	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		InitialTransforms[Index] = Hierarchy->GetGlobalTransformByIndex(BoneIndices[Index], true);
	}

	// Each bone's local tip offset is its child's initial local translation; the last bone repeats the previous offset.
	for (int32 Index = 0; Index < BoneCount - 1; ++Index)
	{
		TipOffsets[Index] = Hierarchy->GetLocalTransformByIndex(BoneIndices[Index + 1], true).GetLocation();
	}
	TipOffsets[BoneCount - 1] = TipOffsets[BoneCount - 2];

	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		TipLengths[Index] = TipOffsets[Index].Size();
		const FVector EndCS = (Index + 1 < BoneCount)
			? InitialTransforms[Index + 1].GetLocation()
			: InitialTransforms[Index].TransformPosition(TipOffsets[Index]);
		RestEndsLocal[Index] = CachedParentInitial.InverseTransformPosition(EndCS);
	}

	if (bUseThighCapsules)
	{
		LeftRestCapALocal = CachedParentInitial.InverseTransformPosition(
			Hierarchy->GetGlobalTransformByIndex(LeftThighIndex, true).GetLocation());
		LeftRestCapBLocal = CachedParentInitial.InverseTransformPosition(
			Hierarchy->GetGlobalTransformByIndex(LeftCalfIndex, true).GetLocation());
		RightRestCapALocal = CachedParentInitial.InverseTransformPosition(
			Hierarchy->GetGlobalTransformByIndex(RightThighIndex, true).GetLocation());
		RightRestCapBLocal = CachedParentInitial.InverseTransformPosition(
			Hierarchy->GetGlobalTransformByIndex(RightCalfIndex, true).GetLocation());
	}

	SimulatedResults.Init(FVector::ZeroVector, BoneCount);
	SpringStates.SetNum(BoneCount);
	for (FVectorSpringState& State : SpringStates)
	{
		State.Reset();
	}

	bValid = true;
	return true;
}

FRigUnit_EllieChainSwing::FRigUnit_EllieChainSwing()
	: StartBone(NAME_None)
	, EndBone(NAME_None)
	, Strength(40.0f)
	, CriticalDamping(0.3f)
	, TargetVelocityAmount(1.0f)
	, MaxSwingDeg(60.0f)
	, GravityZ(0.0f)
	, bUseArmPlane(false)
	, OutAxisLocal(1.0, 0.0, 0.0)
	, MaxOutCm(1.5f)
	, bUseBustSphere(false)
	, BustBone(TEXT("spine_05"))
	, BustCenterLocal(FVector::ZeroVector)
	, BustRadius(15.0f)
	, BustMarginCm(0.0f)
	, bUseThighCapsules(false)
	, LeftThighBone(TEXT("thigh_l"))
	, LeftCalfBone(TEXT("calf_l"))
	, RightThighBone(TEXT("thigh_r"))
	, RightCalfBone(TEXT("calf_r"))
	, ThighRadiusMax(10.7f)
	, ThighRadiusU0(0.25f)
	, ThighRadiusSlope(6.8f)
	, SkirtMarginCm(1.0f)
	, CollisionPasses(2)
{
}

FRigUnit_EllieChainSwing_Execute()
{
	using namespace Ter::EllieChainSwingPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Hierarchy
		|| !WorkData.Update(
			Hierarchy,
			StartBone,
			EndBone,
			bUseBustSphere,
			BustBone,
			bUseThighCapsules,
			LeftThighBone,
			LeftCalfBone,
			RightThighBone,
			RightCalfBone))
	{
		return;
	}

	const FTransform ParentTransform = Hierarchy->GetGlobalTransformByIndex(WorkData.ParentIndex, false);
	const FVector OutAxis = bUseArmPlane
		? ParentTransform.GetRotation().RotateVector(OutAxisLocal)
		: FVector::ZeroVector;

	FVector BustCenter = FVector::ZeroVector;
	double BustRadiusTotal = 0.0;
	if (bUseBustSphere)
	{
		const FTransform BustTransform = Hierarchy->GetGlobalTransformByIndex(WorkData.BustBoneIndex, false);
		BustCenter = BustTransform.TransformPosition(BustCenterLocal);
		BustRadiusTotal = static_cast<double>(BustRadius) + static_cast<double>(BustMarginCm);
	}

	FVector LiveCapA[2];
	FVector LiveCapB[2];
	FVector RestCapA[2];
	FVector RestCapB[2];
	if (bUseThighCapsules)
	{
		LiveCapA[0] = Hierarchy->GetGlobalTransformByIndex(WorkData.LeftThighIndex, false).GetLocation();
		LiveCapB[0] = Hierarchy->GetGlobalTransformByIndex(WorkData.LeftCalfIndex, false).GetLocation();
		LiveCapA[1] = Hierarchy->GetGlobalTransformByIndex(WorkData.RightThighIndex, false).GetLocation();
		LiveCapB[1] = Hierarchy->GetGlobalTransformByIndex(WorkData.RightCalfIndex, false).GetLocation();
		RestCapA[0] = ParentTransform.TransformPosition(WorkData.LeftRestCapALocal);
		RestCapB[0] = ParentTransform.TransformPosition(WorkData.LeftRestCapBLocal);
		RestCapA[1] = ParentTransform.TransformPosition(WorkData.RightRestCapALocal);
		RestCapB[1] = ParentTransform.TransformPosition(WorkData.RightRestCapBLocal);
	}

	const float DeltaTime = ExecuteContext.GetDeltaTime();
	const float AngularFrequency = Strength * 2.0f * PI;
	const float Stiffness = AngularFrequency * AngularFrequency;
	const FVector ForceVec(0.0, 0.0, static_cast<double>(GravityZ));
	const float MaxAngleRad = FMath::DegreesToRadians(MaxSwingDeg);
	const int32 Passes = (bUseArmPlane || bUseBustSphere || bUseThighCapsules) ? FMath::Max(0, CollisionPasses) : 0;

	const int32 BoneCount = WorkData.BoneIndices.Num();
	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		const int32 BoneIdx = WorkData.BoneIndices[Index];
		FTransform BoneTransform = Hierarchy->GetGlobalTransformByIndex(BoneIdx, false);
		const FQuat Rot = BoneTransform.GetRotation();
		const FVector Pos = BoneTransform.GetLocation();
		const double OffsetLen = WorkData.TipLengths[Index];

		const FVector D0 = Rot.RotateVector(WorkData.TipOffsets[Index]);
		const FVector TipRig = Pos + D0;
		const FVector TargetWorld = ExecuteContext.ToWorldSpace(TipRig);

		// Matches FRigUnit_SpringInterpVectorV2_Execute with bUseCurrentInput = false, bInitializeFromTarget = true.
		FVector AdjustedTarget = TargetWorld;
		if (!FMath::IsNearlyZero(Stiffness))
		{
			AdjustedTarget += ForceVec / static_cast<double>(Stiffness);
		}
		else
		{
			WorkData.SpringStates[Index].Velocity += ForceVec * static_cast<double>(DeltaTime);
		}
		WorkData.SimulatedResults[Index] = UKismetMathLibrary::VectorSpringInterp(
			WorkData.SimulatedResults[Index],
			AdjustedTarget,
			WorkData.SpringStates[Index],
			Stiffness,
			CriticalDamping,
			DeltaTime,
			1.0f,
			TargetVelocityAmount,
			false,
			FVector::ZeroVector,
			FVector::ZeroVector,
			true);

		const FVector SimRig = ExecuteContext.ToVMSpace(WorkData.SimulatedResults[Index]);
		const FVector D1 = SimRig - Pos;
		const FQuat SwingQuat = (D0.IsNearlyZero() || D1.IsNearlyZero())
			? FQuat::Identity
			: FRigVMMathLibrary::FindQuatBetweenVectors(D0, D1);

		// Matches FRigVMFunction_MathQuaternionToAxisAndAngle + FloatClamp + QuaternionFromAxisAndAngle.
		FVector Axis = FVector::ZeroVector;
		float Angle = 0.0f;
		SwingQuat.GetNormalized().ToAxisAndAngle(Axis, Angle);
		if (Axis.IsNearlyZero())
		{
			Axis = FVector(1.0, 0.0, 0.0);
			Angle = 0.0f;
		}
		float AngleSign = Angle < 0.0f ? -1.0f : 1.0f;
		Angle = FMath::Abs(Angle);
		if (Angle > TWO_PI)
		{
			Angle = FMath::Fmod(Angle, TWO_PI);
		}
		if (Angle > PI)
		{
			Angle = TWO_PI - Angle;
			AngleSign = -AngleSign;
		}
		Angle *= AngleSign;

		const float ClampedAngle = FMath::Clamp(Angle, 0.0f, MaxAngleRad);
		const FQuat ClampedQuat(Axis.GetUnsafeNormal(), ClampedAngle);
		FVector Cur = ClampedQuat.RotateVector(D0);

		const FVector RestEnd = ParentTransform.TransformPosition(WorkData.RestEndsLocal[Index]);
		const double AllowedBust = bUseBustSphere
			? FMath::Max(0.0, BustRadiusTotal - (RestEnd - BustCenter).Size())
			: 0.0;

		double AllowedCapsule[2] = { 0.0, 0.0 };
		if (bUseThighCapsules)
		{
			for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
			{
				FVector DummyDelta;
				double DummyLen = 0.0;
				double RestDepth = 0.0;
				ComputeCapsulePenetration(
					RestEnd,
					RestCapA[SideIdx],
					RestCapB[SideIdx],
					ThighRadiusMax,
					ThighRadiusU0,
					ThighRadiusSlope,
					SkirtMarginCm,
					DummyDelta,
					DummyLen,
					RestDepth);
				AllowedCapsule[SideIdx] = FMath::Max(0.0, RestDepth);
			}
		}

		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			if (bUseArmPlane)
			{
				const FVector EndPos = Pos + Cur;
				const double Excess = FMath::Max(0.0, FVector::DotProduct(EndPos - RestEnd, OutAxis) - static_cast<double>(MaxOutCm));
				Cur -= OutAxis * Excess;
			}
			if (bUseBustSphere)
			{
				const FVector EndPos = Pos + Cur;
				const FVector Delta = EndPos - BustCenter;
				const double DeltaLen = Delta.Size();
				const double Pen = FMath::Max(0.0, BustRadiusTotal - DeltaLen - AllowedBust);
				Cur += Delta * (Pen / FMath::Max(DeltaLen, 0.0001));
			}
			if (bUseThighCapsules)
			{
				for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
				{
					const FVector EndPos = Pos + Cur;
					FVector Delta;
					double DeltaLen = 0.0;
					double Depth = 0.0;
					ComputeCapsulePenetration(
						EndPos,
						LiveCapA[SideIdx],
						LiveCapB[SideIdx],
						ThighRadiusMax,
						ThighRadiusU0,
						ThighRadiusSlope,
						SkirtMarginCm,
						Delta,
						DeltaLen,
						Depth);
					const double Pen = FMath::Max(0.0, Depth - AllowedCapsule[SideIdx]);
					Cur += Delta * (Pen / FMath::Max(DeltaLen, 0.0001));
				}
			}
			Cur *= (OffsetLen / FMath::Max(Cur.Size(), 0.0001));
		}

		const FQuat FinalQuat = (D0.IsNearlyZero() || Cur.IsNearlyZero())
			? FQuat::Identity
			: FRigVMMathLibrary::FindQuatBetweenVectors(D0, Cur);
		BoneTransform.SetRotation((FinalQuat * Rot).GetNormalized());
		Hierarchy->SetGlobalTransformByIndex(BoneIdx, BoneTransform, false, true);
	}
}
