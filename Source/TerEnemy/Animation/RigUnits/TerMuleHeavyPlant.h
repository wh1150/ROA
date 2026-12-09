// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace Ter::MuleRig
{
	// Hind steps while a reared attack turns: drift that triggers one, how far it lands past the stance toward the turn
	// (a long stride rather than a shuffle; under the trigger so it does not step back), its duration and arc height.
	// A turn of up to ~19 degrees about the hind midpoint stays planted on twisting ankles.
	inline constexpr double HindStepTrigger = 60.0;
	inline constexpr double HindStepLead = 55.0;
	inline constexpr double HindStepDuration = 0.26;
	inline constexpr double HindStepHeight = 40.0;
}

namespace Ter::MuleRig::HeavyPlant
{
	inline constexpr float PlayRate = 0.68f;
	inline constexpr double Release = 0.55;
	inline constexpr double Loaded = 0.19;
	inline constexpr double GroundDriveRate = 1.40;
	inline constexpr double ToeOff = Loaded + (Release - Loaded) / GroundDriveRate;
	inline constexpr double FrontPushEnd = ToeOff + 0.030;
	// Homing: a short twist starts while the front toes still push off, and the turn eases out this many real seconds past the apex.
	inline constexpr double PushTurnStart = ToeOff - 0.08;
	inline constexpr double AimFollowThrough = 0.15;
	inline constexpr double Apex = 0.82;
	// Extra playback seconds on each side of the chassis apex.
	inline constexpr double ApexExtension = 0.065;
	inline constexpr double ApexPlayback = Loaded + (ToeOff - Loaded) * 0.5 + (Apex - ToeOff) / 1.5 + ApexExtension;
	inline constexpr double ArmApex = Apex + 0.11;
	inline constexpr double Impact = 1.23;
	inline constexpr double End = 2.27;

	/** Convert scaled playback seconds to authored seconds for pose and contact events. */
	double MotionTime(double Playback);
	double LegPoseTime(double AttackTime);
	double Replant(int32 Index, double Time);
	FTransform BodyPose(double Time);
	double RiseTimeAtHeight(double HeightFraction);
	FVector ImpactTip(int32 Index);
	/** Absolute toe position in goal space. Entry is the current ground anchor in that space. */
	FVector ToeTarget(int32 Index, double Time, const FVector& Entry, const FVector& Rest);
	double AnkleLoad(double Time, int32 Index);
	double FootFold(double Time, int32 Index);
}
