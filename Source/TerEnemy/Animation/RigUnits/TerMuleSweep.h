#pragma once

#include "CoreMinimal.h"

namespace Ter::MuleRig::Sweep
{
	inline constexpr double LiftStart = 0.10;
	inline constexpr double LiftApex = LiftStart + 0.68;
	inline constexpr double Stomp = LiftApex + 0.18;
	inline constexpr double RaiseLeft = Stomp + 0.09;
	inline constexpr double Launch = RaiseLeft + 0.95;
	inline constexpr double Crash = Launch + 0.67;
	inline constexpr double StrikeStart = Launch + 0.20;
	inline constexpr double StrikeEnd = StrikeStart + 0.24;
	// The hand starts turning in at this forward diagonal, before it crosses the centerline.
	inline constexpr double StrikeContactStart = StrikeStart + (StrikeEnd - StrikeStart) * 0.30;
	// The extended left hand reaches the front centerline as the shoulder finishes its inward swing.
	inline constexpr double StrikeFront = StrikeStart + (StrikeEnd - StrikeStart) * 0.71;
	inline constexpr double SlideEnd = Crash + 0.82;
	inline constexpr double LeftReplant = SlideEnd + 0.51;
	inline constexpr double LeftPlanted = LeftReplant + 0.73;
	inline constexpr double End = SlideEnd + 1.46;

	double Travel(double T);
	double Turn(double T);
	FTransform BodyPose(double T);
	FVector Foot(int32 Side, double T, const FVector& Ground);
	double HingeFold(int32 Side, double T);
	/** Shoulder pitch, steering yaw, housing roll, elbow. Radians about the four physical bearings. */
	FVector4d LeftArmAngles(double T);
	/** Ankle, shin and terminal hand hinge, in radians. */
	FVector LeftWristAngles(double T);
}
