// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleEtaspheraGroundIK.h"

#include "Rigs/RigHierarchy.h"

namespace Ter::MuleGroundIKPrivate
{
	constexpr int32 MuleFootCount = 4;

	static double InterpOffset(
		const double Current,
		const double Target,
		const double DeltaTime,
		const double SpeedIncreasing,
		const double SpeedDecreasing)
	{
		if (DeltaTime <= 0.0)
		{
			return Target;
		}

		const double Speed = Target > Current ? SpeedIncreasing : SpeedDecreasing;
		return FMath::FInterpTo(Current, Target, DeltaTime, Speed);
	}
}

FRigUnit_MuleEtaspheraGroundIK::FRigUnit_MuleEtaspheraGroundIK()
	: PelvisBone(TEXT("Body_008"))
	, bShouldDoIKTrace(true)
	, FootIKAlpha(1.0)
	, TraceStartZ(300.0)
	, TraceEndZ(-300.0)
	, TraceChannel(TraceTypeQuery1)
	, TraceRadius(10.0f)
	, MaxFootOffset(250.0)
	, MaxPelvisOffset(150.0)
	, InterpSpeedIncreasing(10.0)
	, InterpSpeedDecreasing(10.0)
	, PelvisOffset(0.0)
	, HitCount(0)
	, bValid(false)
	, SmoothedPelvisOffset(0.0)
{
	using namespace Ter::MuleGroundIKPrivate;

	InputFeetTransforms.SetNum(MuleFootCount);
	AdaptedFeetTransforms.SetNum(MuleFootCount);
	FootOffsets.Init(0.0, MuleFootCount);
	TraceWorkData.SetNum(MuleFootCount);
	SmoothedFootOffsets.Init(0.0, MuleFootCount);
}

FRigUnit_MuleEtaspheraGroundIK_Execute()
{
	using namespace Ter::MuleGroundIKPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	AdaptedFeetTransforms = InputFeetTransforms;
	HitCount = 0;
	bValid = InputFeetTransforms.Num() == MuleFootCount && ExecuteContext.Hierarchy != nullptr;
	if (!bValid)
	{
		FootOffsets.Init(0.0, MuleFootCount);
		PelvisOffset = 0.0;
		return;
	}

	if (TraceWorkData.Num() != MuleFootCount)
	{
		TraceWorkData.SetNum(MuleFootCount);
	}
	if (SmoothedFootOffsets.Num() != MuleFootCount)
	{
		SmoothedFootOffsets.Init(0.0, MuleFootCount);
	}

	const double DeltaTime = ExecuteContext.GetDeltaTime();
	for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
	{
		// With tracing disabled no probe runs; the offsets still blend back to zero below.
		bool bHit = false;
		FVector HitLocation = FVector::ZeroVector;
		if (bShouldDoIKTrace)
		{
			const FVector FootLocation = InputFeetTransforms[FootIndex].GetLocation();
			const FVector TraceStart(FootLocation.X, FootLocation.Y, TraceStartZ);
			const FVector TraceEnd(FootLocation.X, FootLocation.Y, TraceEndZ);
			FVector HitNormal = FVector::UpVector;
			FRigUnit_SphereTraceByTraceChannel::StaticExecute(
				ExecuteContext,
				TraceStart,
				TraceEnd,
				TraceChannel,
				TraceRadius,
				bHit,
				HitLocation,
				HitNormal,
				TraceWorkData[FootIndex]);
		}

		HitCount += bHit ? 1 : 0;
		const double DesiredOffset = bHit
			? FMath::Clamp(HitLocation.Z, -MaxFootOffset, MaxFootOffset)
			: 0.0;
		SmoothedFootOffsets[FootIndex] = InterpOffset(
			SmoothedFootOffsets[FootIndex],
			DesiredOffset,
			DeltaTime,
			InterpSpeedIncreasing,
			InterpSpeedDecreasing);
	}

	double AverageOffset = 0.0;
	for (const double Offset : SmoothedFootOffsets)
	{
		AverageOffset += Offset;
	}
	AverageOffset /= static_cast<double>(MuleFootCount);
	AverageOffset = FMath::Clamp(AverageOffset, -MaxPelvisOffset, MaxPelvisOffset);
	SmoothedPelvisOffset = InterpOffset(
		SmoothedPelvisOffset,
		AverageOffset,
		DeltaTime,
		InterpSpeedIncreasing,
		InterpSpeedDecreasing);

	FootOffsets = SmoothedFootOffsets;
	PelvisOffset = SmoothedPelvisOffset;
	const double Weight = FMath::Clamp(FootIKAlpha, 0.0, 1.0);
	for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
	{
		FVector Location = AdaptedFeetTransforms[FootIndex].GetLocation();
		Location.Z += SmoothedFootOffsets[FootIndex] * Weight;
		AdaptedFeetTransforms[FootIndex].SetLocation(Location);
	}

	const FRigElementKey PelvisKey(PelvisBone, ERigElementType::Bone);
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	bValid = Hierarchy->GetIndex(PelvisKey) != INDEX_NONE;
	if (!bValid)
	{
		return;
	}

	FTransform PelvisTransform = Hierarchy->GetGlobalTransform(PelvisKey, false);
	FVector PelvisLocation = PelvisTransform.GetLocation();
	PelvisLocation.Z += SmoothedPelvisOffset * Weight;
	PelvisTransform.SetLocation(PelvisLocation);
	Hierarchy->SetGlobalTransform(PelvisKey, PelvisTransform, false, true);
}
