// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Animation/TerRigUnit_EllieSkirtRing.h"

#include "RigVMFunctions/Math/RigVMMathLibrary.h"
#include "Rigs/RigHierarchy.h"
#include "Units/RigUnitContext.h"

namespace Ter::EllieSkirtRingPrivate
{
	static constexpr int32 NumT = 4;
	static constexpr double Ts[NumT] = { 0.0, 0.25, 0.5, 0.75 };

	static bool BuildChain(const URigHierarchy* Hierarchy, const FName Start, const FName End, TArray<int32>& Out)
	{
		Out.Reset();
		const FRigElementKey StartKey(Start, ERigElementType::Bone);
		FRigElementKey Key(End, ERigElementType::Bone);
		while (Key.IsValid())
		{
			const int32 Index = Hierarchy->GetIndex(Key);
			if (Index == INDEX_NONE)
			{
				return false;
			}
			Out.Insert(Index, 0);
			if (Key == StartKey)
			{
				return true;
			}
			Key = Hierarchy->GetFirstParent(Key);
		}
		return false;
	}

	/** Depth (> 0 = inside) of P in the tapered capsule A->B, and the outward unit normal. */
	static double CapsuleDepth(const FVector& P, const FVector& A, const FVector& B, const double RMax, const double U0,
		const double Slope, const double Margin, FVector& OutNormal)
	{
		const FVector AB = B - A;
		const double Den = FMath::Max(FVector::DotProduct(AB, AB), 1.0e-6);
		const double U = FMath::Clamp(FVector::DotProduct(P - A, AB) / Den, 0.0, 1.0);
		const FVector Delta = P - (A + AB * U);
		const double Dist = Delta.Size();
		OutNormal = Dist > 1.0e-6 ? Delta / Dist : FVector::ZeroVector;
		return RMax - FMath::Max(0.0, U - U0) * Slope + Margin - Dist;
	}

	/** Rotates Axis toward Dir by at most MaxRad (both unit). */
	static FVector ClampToCone(const FVector& Axis, const FVector& Dir, const double MaxRad)
	{
		const double Cos = FMath::Clamp(FVector::DotProduct(Axis, Dir), -1.0, 1.0);
		if (FMath::Acos(Cos) <= MaxRad)
		{
			return Dir;
		}
		FVector Perp = Dir - Axis * Cos;
		if (!Perp.Normalize(1.0e-8))
		{
			return Axis;
		}
		return Axis * FMath::Cos(MaxRad) + Perp * FMath::Sin(MaxRad);
	}
}

bool FEllieSkirtRingWorkData::Update(
	const URigHierarchy* Hierarchy,
	const TArrayView<const FName>& StartBones,
	const TArrayView<const FName>& EndBones,
	const FName LeftThighBone,
	const FName LeftCalfBone,
	const FName RightThighBone,
	const FName RightCalfBone,
	const float ThighRadiusMax,
	const float ThighRadiusU0,
	const float ThighRadiusSlope,
	const float SkirtMarginCm)
{
	using namespace Ter::EllieSkirtRingPrivate;

	const FName Caps[4] = { LeftThighBone, LeftCalfBone, RightThighBone, RightCalfBone };
	const float Params[4] = { ThighRadiusMax, ThighRadiusU0, ThighRadiusSlope, SkirtMarginCm };
	const int32 Topology = static_cast<int32>(Hierarchy->GetTopologyVersion());
	bool bSameInputs = bBuilt && Topology == TopologyVersion && TArray<FName>(StartBones) == CachedStartBones && TArray<FName>(EndBones) == CachedEndBones
		&& CachedCapsuleBones.Num() == 4 && CachedParams.Num() == 4;
	for (int32 I = 0; bSameInputs && I < 4; ++I)
	{
		bSameInputs = Caps[I] == CachedCapsuleBones[I] && Params[I] == CachedParams[I];
	}
	if (bSameInputs
		&& (!bValid || Hierarchy->GetGlobalTransformByIndex(WaistParentIndex, true).Equals(CachedWaistInitial, 0.0)))
	{
		return bValid;
	}

	bBuilt = true;
	bValid = false;
	TopologyVersion = Topology;
	CachedStartBones = TArray<FName>(StartBones);
	CachedEndBones = TArray<FName>(EndBones);
	CachedCapsuleBones.SetNum(4);
	CachedParams.SetNum(4);
	CapsuleIndices.Init(INDEX_NONE, 4);
	for (int32 I = 0; I < 4; ++I)
	{
		CachedCapsuleBones[I] = Caps[I];
		CachedParams[I] = Params[I];
	}
	BoneIndices.Reset();
	LastTipOffsets.Reset();
	SegmentLengths.Reset();
	RestDirsInParent.Reset();
	RestDirsInWaist.Reset();
	Allowed.Reset();
	NumChains = 0;
	NumBones = 0;
	WaistParentIndex = INDEX_NONE;

	if (StartBones.Num() < 3 || StartBones.Num() != EndBones.Num())
	{
		return false;
	}
	for (int32 I = 0; I < 4; ++I)
	{
		CapsuleIndices[I] = Hierarchy->GetIndex(FRigElementKey(Caps[I], ERigElementType::Bone));
		if (CapsuleIndices[I] == INDEX_NONE)
		{
			return false;
		}
	}

	// chains: same bone count (>= 1), same parent of the first bone
	TArray<TArray<int32>> Chains;
	for (int32 C = 0; C < StartBones.Num(); ++C)
	{
		TArray<int32>& Chain = Chains.AddDefaulted_GetRef();
		if (!BuildChain(Hierarchy, StartBones[C], EndBones[C], Chain) || Chain.Num() < 1)
		{
			return false;
		}
		if (Chain.Num() != Chains[0].Num())
		{
			return false;
		}
		const FRigElementKey Parent = Hierarchy->GetFirstParent(Hierarchy->GetKey(Chain[0]));
		const int32 ParentIndex = Parent.IsValid() ? Hierarchy->GetIndex(Parent) : INDEX_NONE;
		if (ParentIndex == INDEX_NONE || (C > 0 && ParentIndex != WaistParentIndex))
		{
			return false;
		}
		WaistParentIndex = ParentIndex;
	}
	const int32 NC = Chains.Num();
	const int32 NB = Chains[0].Num();
	const int32 NP = NB + 1;

	// ring order: rest azimuth of the first heads around their centroid (component XY)
	FVector Centroid = FVector::ZeroVector;
	for (const TArray<int32>& Chain : Chains)
	{
		Centroid += Hierarchy->GetGlobalTransformByIndex(Chain[0], true).GetLocation();
	}
	Centroid /= NC;
	TArray<int32> Order;
	for (int32 C = 0; C < NC; ++C)
	{
		Order.Add(C);
	}
	Order.Sort([&](const int32 A, const int32 B)
	{
		const FVector PA = Hierarchy->GetGlobalTransformByIndex(Chains[A][0], true).GetLocation() - Centroid;
		const FVector PB = Hierarchy->GetGlobalTransformByIndex(Chains[B][0], true).GetLocation() - Centroid;
		return FMath::Atan2(PA.Y, PA.X) < FMath::Atan2(PB.Y, PB.X);
	});

	CachedWaistInitial = Hierarchy->GetGlobalTransformByIndex(WaistParentIndex, true);
	TArray<FVector> RestPoints;  // component space, [c * NP + L]
	RestPoints.SetNum(NC * NP);
	for (int32 C = 0; C < NC; ++C)
	{
		const TArray<int32>& Chain = Chains[Order[C]];
		const FVector Tip = NB >= 2
			? Hierarchy->GetLocalTransformByIndex(Chain[NB - 1], true).GetLocation()
			: FVector::ZeroVector;
		if (NB < 2)
		{
			return false;  // the last bone's tip offset repeats its parent's: needs 2+ bones
		}
		LastTipOffsets.Add(Tip);
		for (int32 K = 0; K < NB; ++K)
		{
			BoneIndices.Add(Chain[K]);
			RestPoints[C * NP + K] = Hierarchy->GetGlobalTransformByIndex(Chain[K], true).GetLocation();
		}
		RestPoints[C * NP + NB] = Hierarchy->GetGlobalTransformByIndex(Chain[NB - 1], true).TransformPosition(Tip);
		for (int32 K = 0; K < NB; ++K)
		{
			const FVector Seg = RestPoints[C * NP + K + 1] - RestPoints[C * NP + K];
			SegmentLengths.Add(Seg.Size());
			const FTransform ParentInitial = K == 0
				? CachedWaistInitial
				: Hierarchy->GetGlobalTransformByIndex(Chain[K - 1], true);
			RestDirsInParent.Add(ParentInitial.GetRotation().UnrotateVector(Seg.GetSafeNormal()));
			RestDirsInWaist.Add(CachedWaistInitial.GetRotation().UnrotateVector(Seg.GetSafeNormal()));
		}
	}

	// allowed rest depth per (pair, level, t, side)
	FVector RestA[2], RestB[2];
	for (int32 S = 0; S < 2; ++S)
	{
		RestA[S] = Hierarchy->GetGlobalTransformByIndex(CapsuleIndices[S * 2], true).GetLocation();
		RestB[S] = Hierarchy->GetGlobalTransformByIndex(CapsuleIndices[S * 2 + 1], true).GetLocation();
	}
	Allowed.SetNumZeroed(NC * NB * NumT * 2);
	for (int32 I = 0; I < NC; ++I)
	{
		const int32 J = (I + 1) % NC;
		for (int32 L = 1; L <= NB; ++L)
		{
			for (int32 T = 0; T < NumT; ++T)
			{
				const FVector P = FMath::Lerp(RestPoints[I * NP + L], RestPoints[J * NP + L], Ts[T]);
				for (int32 S = 0; S < 2; ++S)
				{
					FVector N;
					Allowed[((I * NB + (L - 1)) * NumT + T) * 2 + S] = FMath::Max(0.0,
						CapsuleDepth(P, RestA[S], RestB[S], ThighRadiusMax, ThighRadiusU0, ThighRadiusSlope, SkirtMarginCm, N));
				}
			}
		}
	}

	NumChains = NC;
	NumBones = NB;
	bValid = true;
	return true;
}

FRigUnit_EllieSkirtRing::FRigUnit_EllieSkirtRing()
	: LeftThighBone(TEXT("thigh_l"))
	, LeftCalfBone(TEXT("calf_l"))
	, RightThighBone(TEXT("thigh_r"))
	, RightCalfBone(TEXT("calf_r"))
	, ThighRadiusMax(10.7f)
	, ThighRadiusU0(0.25f)
	, ThighRadiusSlope(6.8f)
	, SkirtMarginCm(1.0f)
	, Iterations(8)
	, MaxBoneAngleDeg(45.0f)
	, MaxWaistAngleDeg(120.0f)
	, ResidualCm(0.0f)
{
}

FRigUnit_EllieSkirtRing_Execute()
{
	using namespace Ter::EllieSkirtRingPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	ResidualCm = 0.0f;
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Hierarchy || Iterations <= 0
		|| !WorkData.Update(Hierarchy, StartBones, EndBones, LeftThighBone, LeftCalfBone, RightThighBone, RightCalfBone,
			ThighRadiusMax, ThighRadiusU0, ThighRadiusSlope, SkirtMarginCm))
	{
		return;
	}

	const int32 NC = WorkData.NumChains;
	const int32 NB = WorkData.NumBones;
	const int32 NP = NB + 1;
	const double MaxRad = FMath::DegreesToRadians(static_cast<double>(MaxBoneAngleDeg));
	const double MaxWaistRad = FMath::DegreesToRadians(static_cast<double>(MaxWaistAngleDeg));

	// live (post-spring) pose
	TArray<FVector> P;
	TArray<FVector> LiveDirs;
	TArray<FQuat> LiveRots;
	P.SetNum(NC * NP);
	LiveDirs.SetNum(NC * NB);
	LiveRots.SetNum(NC * NB);
	for (int32 C = 0; C < NC; ++C)
	{
		for (int32 K = 0; K < NB; ++K)
		{
			const FTransform X = Hierarchy->GetGlobalTransformByIndex(WorkData.BoneIndices[C * NB + K], false);
			P[C * NP + K] = X.GetLocation();
			LiveRots[C * NB + K] = X.GetRotation();
		}
		P[C * NP + NB] = Hierarchy->GetGlobalTransformByIndex(WorkData.BoneIndices[C * NB + NB - 1], false)
			.TransformPosition(WorkData.LastTipOffsets[C]);
		for (int32 K = 0; K < NB; ++K)
		{
			LiveDirs[C * NB + K] = (P[C * NP + K + 1] - P[C * NP + K]).GetSafeNormal();
		}
	}
	const FQuat WaistRot = Hierarchy->GetGlobalTransformByIndex(WorkData.WaistParentIndex, false).GetRotation();
	FVector CapA[2], CapB[2];
	for (int32 S = 0; S < 2; ++S)
	{
		CapA[S] = Hierarchy->GetGlobalTransformByIndex(WorkData.CapsuleIndices[S * 2], false).GetLocation();
		CapB[S] = Hierarchy->GetGlobalTransformByIndex(WorkData.CapsuleIndices[S * 2 + 1], false).GetLocation();
	}

	// re-impose lengths top-down with the cone clamp; optionally returns each bone's solved global rotation
	TArray<FQuat> SolvedRots;
	SolvedRots.SetNum(NC * NB);
	auto Reimpose = [&](const int32 C)
	{
		FQuat ParentRot = WaistRot;
		FQuat Accum = FQuat::Identity;  // rotation already applied to this bone by its solved ancestors
		for (int32 K = 0; K < NB; ++K)
		{
			const int32 BI = C * NB + K;
			FVector Dir = (P[C * NP + K + 1] - P[C * NP + K]).GetSafeNormal();
			const FVector Axis = ParentRot.RotateVector(WorkData.RestDirsInParent[BI]).GetSafeNormal();
			if (Dir.IsNearlyZero())
			{
				Dir = Axis;
			}
			if (K > 0)
			{
				Dir = ClampToCone(Axis, Dir, MaxRad);  // bend: no folding against the parent bone
			}
			Dir = ClampToCone(WaistRot.RotateVector(WorkData.RestDirsInWaist[BI]).GetSafeNormal(), Dir, MaxWaistRad);
			P[C * NP + K + 1] = P[C * NP + K] + Dir * WorkData.SegmentLengths[BI];
			const FVector Cur = Accum.RotateVector(LiveDirs[BI]);
			const FQuat Delta = (Cur.IsNearlyZero() || Dir.IsNearlyZero())
				? FQuat::Identity
				: FRigVMMathLibrary::FindQuatBetweenVectors(Cur, Dir);
			Accum = (Delta * Accum).GetNormalized();
			SolvedRots[BI] = (Accum * LiveRots[BI]).GetNormalized();
			ParentRot = SolvedRots[BI];
		}
	};

	const double RMax = ThighRadiusMax, U0 = ThighRadiusU0, Slope = ThighRadiusSlope, Margin = SkirtMarginCm;
	for (int32 It = 0; It < Iterations; ++It)
	{
		for (int32 I = 0; I < NC; ++I)
		{
			const int32 J = (I + 1) % NC;
			for (int32 L = 1; L <= NB; ++L)
			{
				for (int32 T = 0; T < NumT; ++T)
				{
					const double Wa = 1.0 - Ts[T], Wb = Ts[T], Den = Wa * Wa + Wb * Wb;
					for (int32 S = 0; S < 2; ++S)
					{
						const FVector Sample = FMath::Lerp(P[I * NP + L], P[J * NP + L], Ts[T]);
						FVector N;
						const double Pen = CapsuleDepth(Sample, CapA[S], CapB[S], RMax, U0, Slope, Margin, N)
							- WorkData.Allowed[((I * NB + (L - 1)) * NumT + T) * 2 + S];
						if (Pen <= 1.0e-3 || N.IsNearlyZero())
						{
							continue;
						}
						P[I * NP + L] += N * (Wa / Den * Pen);
						P[J * NP + L] += N * (Wb / Den * Pen);
					}
				}
			}
		}
		for (int32 C = 0; C < NC; ++C)
		{
			Reimpose(C);
		}
	}

	// residual (debug output)
	double Residual = 0.0;
	for (int32 I = 0; I < NC; ++I)
	{
		const int32 J = (I + 1) % NC;
		for (int32 L = 1; L <= NB; ++L)
		{
			for (int32 T = 0; T < NumT; ++T)
			{
				for (int32 S = 0; S < 2; ++S)
				{
					FVector N;
					const FVector Sample = FMath::Lerp(P[I * NP + L], P[J * NP + L], Ts[T]);
					Residual = FMath::Max(Residual, CapsuleDepth(Sample, CapA[S], CapB[S], RMax, U0, Slope, 0.0, N)
						- FMath::Max(0.0, WorkData.Allowed[((I * NB + (L - 1)) * NumT + T) * 2 + S] - Margin));
				}
			}
		}
	}
	ResidualCm = static_cast<float>(Residual);

	// write back top-down (the parent write propagates; each child keeps its propagated position, takes its rotation)
	for (int32 C = 0; C < NC; ++C)
	{
		bool bFinite = true;
		for (int32 K = 0; K < NB && bFinite; ++K)
		{
			bFinite = !SolvedRots[C * NB + K].ContainsNaN() && !P[C * NP + K + 1].ContainsNaN();
		}
		if (!bFinite)
		{
			continue;
		}
		for (int32 K = 0; K < NB; ++K)
		{
			const int32 BoneIdx = WorkData.BoneIndices[C * NB + K];
			FTransform X = Hierarchy->GetGlobalTransformByIndex(BoneIdx, false);
			X.SetRotation(SolvedRots[C * NB + K]);
			Hierarchy->SetGlobalTransformByIndex(BoneIdx, X, false, true);
		}
	}
}
