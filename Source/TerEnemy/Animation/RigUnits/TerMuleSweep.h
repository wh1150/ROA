#pragma once

#include "CoreMinimal.h"

namespace Ter::MuleRig::Sweep
{
	inline constexpr double StampTimes[] = {0.845, 0.845 + 0.77, 0.845 + 0.77 + 0.50};
	inline constexpr double LastStamp = StampTimes[2];
	inline constexpr double RaiseLeft = LastStamp + 0.09;
	inline constexpr double Launch = RaiseLeft + 0.95;
	inline constexpr double Crash = Launch + 0.67;
	inline constexpr double StrikeStart = Launch + 0.20;
	inline constexpr double StrikeEnd = StrikeStart + 0.24;
	// The hand starts turning in at this forward diagonal, before it crosses the centerline.
	inline constexpr double StrikeContactStart = StrikeStart + (StrikeEnd - StrikeStart) * 0.30;
	// The extended left hand reaches the front centerline as the shoulder finishes its inward swing.
	inline constexpr double StrikeFront = StrikeStart + (StrikeEnd - StrikeStart) * 0.71;
	inline constexpr double SlideEnd = Crash + 0.82;
	inline constexpr double BrakeContact = Crash + 0.235;
	inline constexpr double End = SlideEnd + 1.46;
	inline constexpr double LeftReplant = SlideEnd + 0.35;
	inline constexpr double LeftDescent = LeftReplant + 0.405;
	inline constexpr double LeftPlanted = SlideEnd + 0.93;
	inline constexpr double RightRelease = LeftPlanted + 0.095;
	inline constexpr double RightPlanted = End - 0.025;

	double Travel(double T);
	/** Sample only the first two regular combo strokes, replaying the opener for the third stamp. */
	double StampSourceTime(double T);
	double Turn(double T);
	double RightRecoveryStep(double T);
	FTransform BodyPose(double T);
	FVector Foot(int32 Side, double T, const FVector& Ground);
	double HingeFold(int32 Side, double T);
	/** Shoulder pitch, steering yaw, housing roll, elbow. Radians about the four physical bearings. */
	FVector4d LeftArmAngles(double T, const FVector4d& PlantedAngles);
	/** Ankle, shin and terminal hand hinge, in radians. */
	FVector LeftWristAngles(double T);
}
