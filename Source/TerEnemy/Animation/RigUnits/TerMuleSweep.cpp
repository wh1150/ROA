#include "Animation/RigUnits/TerMuleSweep.h"

namespace Ter::MuleRig::Sweep
{
	static double Ease(double T, double A, double B) { return FMath::SmoothStep(A, B, T); }
	static double Pulse(double T, double A, double B, double C) { return Ease(T, A, B) * (1.0 - Ease(T, B, C)); }
	static double Phase(double T, double A, double B) { return FMath::Clamp((T - A) / (B - A), 0.0, 1.0); }

	// Set the weight over the planted feet, hold it there, then drive off at takeoff.
	static double LaunchLoad(double T, double Start)
	{
		return Ease(T, Start, Launch - 0.26) * (1.0 - Ease(T, Launch, Launch + 0.15));
	}

	double Travel(double T)
	{
		const double U = Phase(T, Launch, Crash);
		// The hind feet apply the impulse at takeoff. The hull carries its speed
		// through flight and loses it to ground friction after it lands.
		constexpr double Push = 0.18;
		const double Distance = U < Push ? U * U / (2.0 * Push) : U - 0.5 * Push;
		constexpr double AirDistance = 442.0;
		constexpr double Speed = AirDistance / ((Crash - Launch) * (1.0 - 0.5 * Push));
		const double V = Phase(T, Crash, SlideEnd);
		// Enter the skid at flight speed; friction on the folded arm and belly consumes it early.
		const double Skid = V * (1.0 - V + V * V / 3.0);
		return AirDistance * Distance / (1.0 - 0.5 * Push) + Speed * (SlideEnd - Crash) * Skid;
	}

	double Turn(double T)
	{
		return 23.0 * Ease(T, StrikeStart + 0.045, Crash)
			+ 7.0 * Ease(T, StrikeFront, Crash + 0.23);
	}

	FVector4d LeftArmAngles(double T)
	{
		const double Strike = Phase(T, StrikeStart, StrikeEnd);
		const double Swing = Ease(T, StrikeStart, StrikeFront);
		const double Wrap = Ease(Strike, 0.5, 1.0);
		const FVector4d Open(-70, 56, 90, 59), Across(-78, 12, 90, 60);
		const FVector4d Crossed(-62, 32, 82, -1), Landed(-29, 31, 103, -1);
		// Strike straight from the loaded stance. Keep the elbow folded as the
		// shoulder follows the falling chassis into its flat contact pose.
		const double Fall = Phase(T, StrikeEnd, Crash);
		FVector4d Angles = Open + (Across - Open) * Swing + (Crossed - Across) * Wrap
			+ (Landed - Crossed) * (Fall * (0.65 + 0.35 * Fall));
		// The hull launches first. Leave the arm wide, then pull the inner forearm across the chest line.
		const double Trail = Ease(T, Launch, Launch + 0.15) * (1.0 - Swing);
		Angles.Y += 7.0 * Trail;
		Angles.W -= 9.0 * Trail;
		// Yield at the shoulder as the hull compresses and rebounds over the flat arm.
		Angles.X += 8.0 * Pulse(T, Crash, Crash + 0.055, Crash + 0.16)
			- 3.0 * Pulse(T, Crash + 0.055, Crash + 0.20, Crash + 0.40) - 28.0 * Ease(T, SlideEnd + 0.08, LeftReplant + 0.015);
		return Angles * (UE_DOUBLE_PI / 180.0);
	}

	FVector LeftWristAngles(double T)
	{
		const double Strike = Phase(T, StrikeStart, StrikeEnd);
		const double Wrist = Ease(Strike, 0.30, 0.94);
		const double Hand = Ease(Strike, 0.37, 1.0);
		return FVector(9.0 - 3.5 * Wrist, 55.0 - 40.0 * Wrist, -10.0 - 31.0 * Hand) * (UE_DOUBLE_PI / 180.0);
	}

	FTransform BodyPose(double T)
	{
		const double Load = Pulse(T, 0.0, 0.12, LiftApex - 0.04);
		const double Lift = Pulse(T, LiftStart, LiftApex - 0.02, Stomp);
		const double Stamp = Pulse(T, Stomp - 0.04, Stomp + 0.09, Stomp + 0.32);
		const double Coil = LaunchLoad(T, Stomp);
		// The three planted feet stay put while the chassis loads the hind legs.
		const double RockBack = LaunchLoad(T, Launch - 0.64);
		const double Air = Phase(T, Launch, Crash);
		const double Settle = 1.0 - Ease(T, SlideEnd - 0.05, End - 0.08);
		const double Drop = Air * Air * Settle;
		const double Flight = 4.0 * Air * (1.0 - Air);
		const double Catch = Pulse(T, Crash, Crash + 0.055, Crash + 0.16);
		const double Bounce = Pulse(T, Crash + 0.045, Crash + 0.20, Crash + 0.45);
		const double Brace = Pulse(T, SlideEnd - 0.02, SlideEnd + 0.32, SlideEnd + 1.05);
		const double Pitch = 13.0 * Lift - 6.0 * Stamp + 4.0 * RockBack + 7.0 * Flight - 26.0 * Drop - 3.0 * Catch + 1.5 * Bounce;
		const double Roll = 6.0 * Load - 8.0 * Coil - 10.0 * Drop + 0.8 * Bounce - 4.0 * Brace;
		const double Recoil = Pulse(T, StrikeStart, StrikeStart + 0.09, StrikeEnd + 0.10);
		return FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(-9.0 * Coil + 5.0 * Flight - 5.0 * Recoil))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)),
			FVector(16.0 * Load - 18.0 * Coil - 15.0 * Drop - 11.0 * Brace,
				-10.0 * Coil - 62.0 * RockBack + 32.0 * Drop, -14.0 * Load + 21.0 * Lift - 22.0 * Stamp - 25.0 * Coil - 10.0 * RockBack
				+ 88.0 * Flight - 179.0 * Drop - 12.0 * Catch + 6.0 * Bounce));
	}

	FVector Foot(int32 Side, double T, const FVector& Ground)
	{
		const double Z = Ground.Z;
		if (Side == 1)
		{
			const FVector Plant(-118, 340, Z);
			const double Lift = Ease(T, LiftStart, LiftApex);
			FVector P = FMath::Lerp(Ground, Plant, Lift);
			const double Down = Phase(T, LiftApex, Stomp);
			P.Z += 203.0 * Lift * (1.0 - Down * Down);
			P = FMath::Lerp(P, FVector(-285, 251, Z), Ease(T, Launch, Launch + 0.49));
			P.Z += 105.0 * Ease(T, Launch, Launch + 0.29) * (1.0 - Ease(T, Crash - 0.13, Crash + 0.08));
			const double Step = Ease(T, SlideEnd, SlideEnd + 0.55);
			return FMath::Lerp(P, Ground, Step) + FVector::UpVector * (44.0 * Pulse(T, SlideEnd, SlideEnd + 0.25, SlideEnd + 0.55));
		}
		if (Side == 0)
		{
			// The rig owns the swinging hand until recovery. Its last world-space
			// contact is the start of the step back to this locomotion target.
			return Ground;
		}
		// Both hind legs finish driving before they trail the airborne hull.
		const double Land = Side == 3 ? Crash + 0.13 : Crash + 0.23;
		const double Gather = SlideEnd + (Side == 3 ? 0.15 : 0.46);
		const double Reach = Ease(T, Launch, Launch + 0.37) * (1.0 - Ease(T, Gather, Gather + 0.48));
		return Ground + FVector(0.0, -96.0 * Reach, 98.0 * Pulse(T, Launch + 0.055, Launch + 0.38, Land)
			+ 35.0 * Pulse(T, Gather, Gather + 0.21, Gather + 0.48));
	}

	double HingeFold(int32 Side, double T)
	{
		const double Preload = (Side == 0 || Side == 3) ? 15.0 * Pulse(T, 0.0, 0.105, LiftStart + 0.50) : 0.0;
		const double Drive = Side == 0 ? 0.0 : 13.0 * LaunchLoad(T, Stomp);
		const double LastPush = Side == 1 ? 9.0 * Pulse(T, Launch - 0.055, Launch + 0.065, Launch + 0.18) : 0.0;
		const double Impact = (Side < 2 ? 16.0 : 8.0) * Pulse(T, Crash - 0.01, Crash + 0.07, Crash + 0.32);
		return Preload + Drive + LastPush + Impact;
	}
}
