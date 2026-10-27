// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleChainDynamics.h"

#include "Rigs/RigHierarchy.h"

namespace Ter::MuleChainDynamicsPrivate
{
	constexpr double SubstepRate = 120.0;
	constexpr double WorldGravity = 980.0;
	constexpr double MaxDeltaTime = 0.1;
	constexpr double TeleportDistance = 500.0;
	// Arch-plane chord angle tolerance for the curvature search (~0.005 cm at the spring tip).
	constexpr double CurvatureAngleTolerance = 1.0e-5;
	constexpr int32 MaxCurvatureIterations = 24;

	static bool BuildChain(
		const URigHierarchy* Hierarchy,
		const FName Start,
		const FName End,
		TArray<FRigElementKey>& OutChain)
	{
		OutChain.Reset();
		const FRigElementKey StartKey(Start, ERigElementType::Bone);
		FRigElementKey Key(End, ERigElementType::Bone);
		while (Key.IsValid() && Hierarchy->GetIndex(Key) != INDEX_NONE)
		{
			OutChain.Insert(Key, 0);
			if (Key == StartKey)
			{
				return true;
			}
			Key = Hierarchy->GetFirstParent(Key);
		}
		return false;
	}

	static FVector CurrentRestPoint(const URigHierarchy* Hierarchy, const int32 DriverIndex, const FVector& InitialPoint)
	{
		return Hierarchy->GetGlobalTransformByIndex(DriverIndex, false).TransformPosition(
			Hierarchy->GetGlobalTransformByIndex(DriverIndex, true).InverseTransformPosition(InitialPoint));
	}

	// Moves each chain bone onto Points[i] and aims it at Points[i + 1] (root to tip; children keep
	// their globals until set). Points are in Control Rig global space, one more than the bones.
	static void AimChainAlongPoints(
		URigHierarchy* Hierarchy,
		const FMuleChainCache& Cache,
		const TArray<FVector>& Points)
	{
		for (int32 Index = 0; Index < Cache.BoneIndices.Num(); ++Index)
		{
			FTransform Current = Hierarchy->GetGlobalTransformByIndex(Cache.BoneIndices[Index], false);
			const FVector CurrentAim = Current.GetRotation().RotateVector(Cache.AimAxes[Index]).GetSafeNormal();
			const FVector DesiredAim = (Points[Index + 1] - Points[Index]).GetSafeNormal();
			Current.SetRotation((FQuat::FindBetweenNormals(CurrentAim, DesiredAim) * Current.GetRotation()).GetNormalized());
			Current.SetLocation(Points[Index]);
			Hierarchy->SetGlobalTransformByIndex(Cache.BoneIndices[Index], Current, false, false);
		}
	}

	static double SignedAngleAroundAxis(const FVector& From, const FVector& To, const FVector& Axis)
	{
		const FVector A = FVector::VectorPlaneProject(From, Axis);
		const FVector B = FVector::VectorPlaneProject(To, Axis);
		return FMath::Atan2(FVector::DotProduct(Axis, FVector::CrossProduct(A, B)), FVector::DotProduct(A, B));
	}
}

bool FMuleChainCache::Update(
	const URigHierarchy* Hierarchy,
	const FName StartBone,
	const FName EndBone,
	const FVector& TipRestPosition,
	const FName TipSpace)
{
	using namespace Ter::MuleChainDynamicsPrivate;

	const int32 Topology = static_cast<int32>(Hierarchy->GetTopologyVersion());
	if (bBuilt
		&& Topology == TopologyVersion
		&& StartBone == CachedStartBone
		&& EndBone == CachedEndBone
		&& TipSpace == CachedTipSpace
		&& TipRestPosition == CachedTipRestPosition)
	{
		// Topology is unchanged; the rest data is still current unless an initial transform moved.
		bool bInitialPoseUnchanged = true;
		for (int32 Index = 0; bValid && bInitialPoseUnchanged && Index < BoneIndices.Num(); ++Index)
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
	TopologyVersion = Topology;
	CachedStartBone = StartBone;
	CachedEndBone = EndBone;
	CachedTipSpace = TipSpace;
	CachedTipRestPosition = TipRestPosition;
	BoneIndices.Reset();
	RestLengths.Reset();
	AimAxes.Reset();
	InitialTransforms.Reset();
	TipSpaceIndex = INDEX_NONE;

	TArray<FRigElementKey> Keys;
	bValid = BuildChain(Hierarchy, StartBone, EndBone, Keys);
	if (bValid && !TipSpace.IsNone())
	{
		TipSpaceIndex = Hierarchy->GetIndex(FRigElementKey(TipSpace, ERigElementType::Bone));
		bValid = TipSpaceIndex != INDEX_NONE;
	}
	if (!bValid)
	{
		return false;
	}

	for (const FRigElementKey& Key : Keys)
	{
		BoneIndices.Add(Hierarchy->GetIndex(Key));
	}
	for (int32 Index = 0; Index < BoneIndices.Num(); ++Index)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransformByIndex(BoneIndices[Index], true);
		const FVector InitialNext = Index + 1 < BoneIndices.Num()
			? Hierarchy->GetGlobalTransformByIndex(BoneIndices[Index + 1], true).GetLocation()
			: TipRestPosition;
		RestLengths.Add(FMath::Max(FVector::Distance(Initial.GetLocation(), InitialNext), UE_DOUBLE_KINDA_SMALL_NUMBER));
		AimAxes.Add(Initial.GetRotation().UnrotateVector(InitialNext - Initial.GetLocation()).GetSafeNormal());
		InitialTransforms.Add(Initial);
	}
	return true;
}

FRigUnit_MuleChainDynamics::FRigUnit_MuleChainDynamics()
	: StartBone(NAME_None)
	, EndBone(NAME_None)
	, TipRestPosition(FVector::ZeroVector)
	, bPinTip(false)
	, TipSpace(TEXT("Body_008"))
	, Stiffness(40.0)
	, PoseMatch(0.5)
	, TipStiffnessScale(0.5)
	, Damping(1.0)
	, GravityScale(0.1)
	, LengthStiffness(1.0)
	, MaxStretch(1.0)
	, Alpha(1.0)
	, Iterations(8)
	, bReset(false)
	, TipOffset(0.0)
	, bValid(false)
{
}

FRigUnit_MuleChainDynamics_Execute()
{
	using namespace Ter::MuleChainDynamicsPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	TipOffset = 0.0;
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	bValid = Hierarchy != nullptr
		&& ChainCache.Update(Hierarchy, StartBone, EndBone, TipRestPosition, bPinTip ? TipSpace : NAME_None);
	if (!bValid)
	{
		return;
	}

	const double Weight = FMath::Clamp(Alpha, 0.0, 1.0);
	if (Weight <= 0.0)
	{
		// Sleep: leave the incoming pose untouched; the next active evaluation restarts from it.
		Positions.Reset();
		PreviousPositions.Reset();
		PreviousTargets.Reset();
		return;
	}

	const TArray<int32>& Chain = ChainCache.BoneIndices;
	const TArray<double>& RestLengths = ChainCache.RestLengths;
	const int32 BoneCount = Chain.Num();
	const int32 PointCount = BoneCount + 1;
	const FTransform& ToWorld = ExecuteContext.GetToWorldSpaceTransform();

	// Incoming pose (joint heads + tip) in world space.
	Targets.SetNum(PointCount);
	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		Targets[Index] = ToWorld.TransformPosition(Hierarchy->GetGlobalTransformByIndex(Chain[Index], false).GetLocation());
	}
	Targets[BoneCount] = ToWorld.TransformPosition(
		CurrentRestPoint(Hierarchy, bPinTip ? ChainCache.TipSpaceIndex : Chain.Last(), TipRestPosition));

	if (bReset
		|| Positions.Num() != PointCount
		|| PreviousPositions.Num() != PointCount
		|| PreviousTargets.Num() != PointCount
		|| FVector::Distance(Positions[0], Targets[0]) > TeleportDistance)
	{
		Positions = Targets;
		PreviousPositions = Targets;
		PreviousTargets = Targets;
	}

	const double DeltaTime = FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, MaxDeltaTime);
	if (DeltaTime > 0.0)
	{
		const int32 SubSteps = FMath::Max(1, FMath::CeilToInt(DeltaTime * SubstepRate));
		const double Step = DeltaTime / SubSteps;
		const double VelocityKeep = FMath::Exp(-FMath::Max(Damping, 0.0) * Step);
		const FVector Gravity(0.0, 0.0, -WorldGravity * GravityScale);
		const double MinRatio = 1.0 / FMath::Max(MaxStretch, 1.0);
		const double MaxRatio = FMath::Max(MaxStretch, 1.0);
		StepTargets.SetNum(PointCount);

		for (int32 SubStep = 0; SubStep < SubSteps; ++SubStep)
		{
			const double Blend = static_cast<double>(SubStep + 1) / SubSteps;
			for (int32 Index = 0; Index < PointCount; ++Index)
			{
				StepTargets[Index] = FMath::Lerp(PreviousTargets[Index], Targets[Index], Blend);
			}

			// Verlet integration; each point is pulled toward the incoming shape relative to its simulated parent.
			for (int32 Index = 1; Index < PointCount; ++Index)
			{
				if (bPinTip && Index == BoneCount)
				{
					continue;
				}
				const double Along = static_cast<double>(Index) / BoneCount;
				const double PointStiffness = Stiffness * FMath::Lerp(1.0, TipStiffnessScale, Along);
				const FVector ShapeTarget = FMath::Lerp(
					Positions[Index - 1] + (StepTargets[Index] - StepTargets[Index - 1]),
					StepTargets[Index],
					FMath::Clamp(PoseMatch, 0.0, 1.0));
				const FVector Acceleration = Gravity + PointStiffness * (ShapeTarget - Positions[Index]);
				const FVector Velocity = (Positions[Index] - PreviousPositions[Index]) * VelocityKeep;
				PreviousPositions[Index] = Positions[Index];
				Positions[Index] += Velocity + Acceleration * Step * Step;
			}
			Positions[0] = PreviousPositions[0] = StepTargets[0];
			if (bPinTip)
			{
				Positions[BoneCount] = PreviousPositions[BoneCount] = StepTargets[BoneCount];
			}

			// Length constraints: an elastic pull toward rest length first, then the hard stretch limit.
			for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
			{
				for (int32 Index = 0; Index < BoneCount; ++Index)
				{
					const FVector Delta = Positions[Index + 1] - Positions[Index];
					const double Length = Delta.Size();
					if (Length <= UE_DOUBLE_KINDA_SMALL_NUMBER)
					{
						continue;
					}
					double Desired = Iteration == 0
						? FMath::Lerp(Length, RestLengths[Index], LengthStiffness)
						: Length;
					Desired = FMath::Clamp(Desired, RestLengths[Index] * MinRatio, RestLengths[Index] * MaxRatio);
					const double WeightA = Index == 0 ? 0.0 : 1.0;
					const double WeightB = bPinTip && Index + 1 == BoneCount ? 0.0 : 1.0;
					if (WeightA + WeightB <= 0.0)
					{
						continue;
					}
					const FVector Correction = Delta * ((Length - Desired) / Length / (WeightA + WeightB));
					Positions[Index] += Correction * WeightA;
					Positions[Index + 1] -= Correction * WeightB;
				}
			}
		}
	}
	PreviousTargets = Targets;
	TipOffset = FVector::Distance(Positions[BoneCount], Targets[BoneCount]);

	// Re-aim the bones along the simulated points (root to tip; children keep their globals until set).
	FinalPoints.SetNum(PointCount);
	for (int32 Index = 0; Index < PointCount; ++Index)
	{
		FinalPoints[Index] = ToWorld.InverseTransformPosition(FMath::Lerp(Targets[Index], Positions[Index], Weight));
	}
	AimChainAlongPoints(Hierarchy, ChainCache, FinalPoints);
}

FRigUnit_MuleSpringBend::FRigUnit_MuleSpringBend()
	: StartBone(NAME_None)
	, EndBone(NAME_None)
	, TipRestPosition(FVector::ZeroVector)
	, Frequency(1.2)
	, DampingRatio(0.15)
	, GravityScale(0.0)
	, MinCurvatureScale(0.4)
	, MaxCurvatureScale(1.8)
	, MaxSideBend(30.0)
	, MaxStretch(1.06)
	, Alpha(1.0)
	, bReset(false)
	, CurvatureScale(1.0)
	, SideBend(0.0)
	, Stretch(1.0)
	, bValid(false)
	, TipPosition(FVector::ZeroVector)
	, TipVelocity(FVector::ZeroVector)
	, PreviousTarget(FVector::ZeroVector)
	, bInitialized(false)
	, PreviousScale(1.0)
{
}

FRigUnit_MuleSpringBend_Execute()
{
	using namespace Ter::MuleChainDynamicsPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	bValid = Hierarchy != nullptr
		&& ChainCache.Update(Hierarchy, StartBone, EndBone, TipRestPosition, NAME_None)
		&& ChainCache.BoneIndices.Num() >= 2;
	if (!bValid)
	{
		return;
	}

	const double Weight = FMath::Clamp(Alpha, 0.0, 1.0);
	if (Weight <= 0.0)
	{
		// Sleep: leave the incoming pose untouched; the next active evaluation restarts from it.
		bInitialized = false;
		CurvatureScale = 1.0;
		SideBend = 0.0;
		Stretch = 1.0;
		return;
	}

	const TArray<int32>& Chain = ChainCache.BoneIndices;
	const int32 BoneCount = Chain.Num();
	const FTransform& ToWorld = ExecuteContext.GetToWorldSpaceTransform();

	// Incoming pose: joint heads + tip, segment directions/lengths, the arch plane and its rest bends.
	Anim.SetNum(BoneCount + 1);
	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		Anim[Index] = Hierarchy->GetGlobalTransformByIndex(Chain[Index], false).GetLocation();
	}
	Anim[BoneCount] = CurrentRestPoint(Hierarchy, Chain.Last(), TipRestPosition);
	Directions.SetNum(BoneCount);
	Lengths.SetNum(BoneCount);
	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		const FVector Segment = Anim[Index + 1] - Anim[Index];
		Lengths[Index] = Segment.Size();
		Directions[Index] = Segment.GetSafeNormal();
	}
	const FVector Root = Anim[0];
	FVector PlaneNormal = FVector::CrossProduct(Directions[0], Directions.Last());
	if (!PlaneNormal.Normalize())
	{
		PlaneNormal = FVector::CrossProduct(Directions[0], FVector::UpVector);
		if (!PlaneNormal.Normalize())
		{
			PlaneNormal = FVector::XAxisVector;
		}
	}
	// Cumulative rest bend about the plane normal up to each segment (segment 0 is the clamped base).
	CumulativeBend.SetNum(BoneCount);
	CumulativeBend[0] = 0.0;
	for (int32 Index = 1; Index < BoneCount; ++Index)
	{
		CumulativeBend[Index] = CumulativeBend[Index - 1]
			+ SignedAngleAroundAxis(Directions[Index - 1], Directions[Index], PlaneNormal);
	}
	const FVector Chord = (Anim[BoneCount] - Root).GetSafeNormal();
	FVector SideAxis = FVector::CrossProduct(PlaneNormal, Chord);
	SideAxis.Normalize();

	auto BuildShape = [&](const double Scale, const double Side, const double StretchRatio)
	{
		Shape.SetNum(BoneCount + 1);
		Shape[0] = Root;
		for (int32 Index = 0; Index < BoneCount; ++Index)
		{
			const double SideAngle = Side * static_cast<double>(Index) / (BoneCount - 1);
			const FVector Direction = FQuat(SideAxis, SideAngle).RotateVector(
				FQuat(PlaneNormal, (Scale - 1.0) * CumulativeBend[Index]).RotateVector(Directions[Index]));
			Shape[Index + 1] = Shape[Index] + Direction * Lengths[Index] * StretchRatio;
		}
	};

	// Tip dynamics in world space.
	const FVector Target = ToWorld.TransformPosition(Anim[BoneCount]);
	if (!bInitialized || bReset || FVector::Distance(TipPosition, Target) > TeleportDistance)
	{
		TipPosition = PreviousTarget = Target;
		TipVelocity = FVector::ZeroVector;
		PreviousScale = 1.0;
		bInitialized = true;
	}
	const double DeltaTime = FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, MaxDeltaTime);
	if (DeltaTime > 0.0)
	{
		const double Omega = UE_DOUBLE_TWO_PI * FMath::Max(Frequency, 0.05);
		const double Zeta = FMath::Max(DampingRatio, 0.0);
		const FVector Gravity(0.0, 0.0, -WorldGravity * GravityScale);
		const int32 SubSteps = FMath::Max(1, FMath::CeilToInt(DeltaTime * SubstepRate));
		const double Step = DeltaTime / SubSteps;
		for (int32 SubStep = 0; SubStep < SubSteps; ++SubStep)
		{
			const FVector StepTarget = FMath::Lerp(PreviousTarget, Target, static_cast<double>(SubStep + 1) / SubSteps);
			TipVelocity += (Omega * Omega * (StepTarget - TipPosition) - 2.0 * Zeta * Omega * TipVelocity + Gravity) * Step;
			TipPosition += TipVelocity * Step;
		}
	}
	PreviousTarget = Target;

	// Map the simulated tip onto the three whole-chain modes.
	const FVector SimTip = ToWorld.InverseTransformPosition(TipPosition);
	const FVector ToSim = SimTip - Root;
	const double MinScale = FMath::Max(MinCurvatureScale, 0.0);
	const double MaxScale = FMath::Max(MaxCurvatureScale, MinScale);
	const double WantedPlaneAngle = SignedAngleAroundAxis(Directions[0], ToSim, PlaneNormal);
	// Chord angle error for a bend scale; it rises monotonically with the scale for a convex arch.
	auto AngleError = [&](const double Scale)
	{
		BuildShape(Scale, 0.0, 1.0);
		return SignedAngleAroundAxis(Directions[0], Shape.Last() - Root, PlaneNormal) - WantedPlaneAngle;
	};

	// Start from last frame's scale (usually already within tolerance), then bracket toward the limit
	// on the needed side and refine with Illinois regula falsi until the angle tolerance is met.
	double Scale = FMath::Clamp(PreviousScale, MinScale, MaxScale);
	const double StartError = AngleError(Scale);
	if (FMath::Abs(StartError) > CurvatureAngleTolerance)
	{
		const bool bNeedsMore = StartError < 0.0;
		const double Limit = bNeedsMore ? MaxScale : MinScale;
		const double LimitError = AngleError(Limit);
		if (bNeedsMore ? LimitError <= 0.0 : LimitError >= 0.0)
		{
			Scale = Limit;
		}
		else
		{
			double Low = bNeedsMore ? Scale : Limit;
			double LowError = bNeedsMore ? StartError : LimitError;
			double High = bNeedsMore ? Limit : Scale;
			double HighError = bNeedsMore ? LimitError : StartError;
			int32 LastSide = 0;
			for (int32 Iteration = 0; Iteration < MaxCurvatureIterations; ++Iteration)
			{
				Scale = (Low * HighError - High * LowError) / (HighError - LowError);
				const double Error = AngleError(Scale);
				if (FMath::Abs(Error) <= CurvatureAngleTolerance)
				{
					break;
				}
				if (Error < 0.0)
				{
					Low = Scale;
					LowError = Error;
					HighError *= LastSide == -1 ? 0.5 : 1.0;
					LastSide = -1;
				}
				else
				{
					High = Scale;
					HighError = Error;
					LowError *= LastSide == 1 ? 0.5 : 1.0;
					LastSide = 1;
				}
			}
		}
	}
	PreviousScale = Scale;

	// Sideways: the chord tilts out of the arch plane by about the length-weighted mean of each
	// segment's share of the total side bend.
	double SideWeight = 0.0;
	double TotalLength = 0.0;
	for (int32 Index = 0; Index < BoneCount; ++Index)
	{
		SideWeight += Lengths[Index] * static_cast<double>(Index) / (BoneCount - 1);
		TotalLength += Lengths[Index];
	}
	SideWeight = FMath::Max(SideWeight / FMath::Max(TotalLength, UE_DOUBLE_SMALL_NUMBER), 0.1);
	const FVector AnimChord = Anim[BoneCount] - Root;
	const double SideAngle = FMath::Asin(FMath::Clamp(FVector::DotProduct(ToSim.GetSafeNormal(), PlaneNormal), -1.0, 1.0))
		- FMath::Asin(FMath::Clamp(FVector::DotProduct(AnimChord.GetSafeNormal(), PlaneNormal), -1.0, 1.0));
	// Rotating about SideAxis (= Normal x Chord) by +angle tilts the chord toward -Normal.
	const double MaxSide = FMath::DegreesToRadians(MaxSideBend);
	const double UnclampedSide = -SideAngle / SideWeight;
	const double Side = FMath::Clamp(UnclampedSide, -MaxSide, MaxSide);

	BuildShape(Scale, Side, 1.0);
	const double MaxRatio = FMath::Max(MaxStretch, 1.0);
	const double UnclampedStretch = ToSim.Size() / FMath::Max((Shape.Last() - Root).Size(), UE_DOUBLE_SMALL_NUMBER);
	const double StretchRatio = FMath::Clamp(UnclampedStretch, 1.0 / MaxRatio, MaxRatio);
	BuildShape(Scale, Side, StretchRatio);

	// When a mode hit its limit, hold the simulated tip at that edge instead of letting it run past it.
	const bool bClamped = Scale <= MinScale || Scale >= MaxScale
		|| UnclampedSide != Side || UnclampedStretch != StretchRatio;
	const FVector Realized = ToWorld.TransformPosition(Shape.Last());
	const FVector Overshoot = TipPosition - Realized;
	if (bClamped && Overshoot.SizeSquared() > UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		const FVector Outward = Overshoot.GetSafeNormal();
		TipPosition = Realized;
		TipVelocity -= Outward * FMath::Max(0.0, FVector::DotProduct(TipVelocity, Outward));
	}

	CurvatureScale = Scale;
	SideBend = FMath::RadiansToDegrees(Side);
	Stretch = StretchRatio;

	for (int32 Index = 0; Index <= BoneCount; ++Index)
	{
		Shape[Index] = FMath::Lerp(Anim[Index], Shape[Index], Weight);
	}
	AimChainAlongPoints(Hierarchy, ChainCache, Shape);
}
