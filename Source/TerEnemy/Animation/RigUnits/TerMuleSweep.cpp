#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"

namespace Ter::MuleRig::Sweep
{
	static double Ease(double T, double A, double B) { return FMath::SmoothStep(A, B, T); }
	static double Pulse(double T, double A, double B, double C) { return Ease(T, A, B) * (1.0 - Ease(T, B, C)); }
	static double Phase(double T, double A, double B) { return FMath::Clamp((T - A) / (B - A), 0.0, 1.0); }

	static double BrakeLoad(double T)
	{
		return Ease(T, Crash + 0.13, Crash + 0.52) * (1.0 - Ease(T, SlideEnd + 0.065, SlideEnd + 0.48));
	}

	static double TailSettle(double T)
	{
		return Pulse(T, SlideEnd - 0.285, SlideEnd, SlideEnd + 0.38);
	}

	double RightRecoveryStep(double T)
	{
		return Ease(T, RightRelease, RightPlanted);
	}

	double StampSourceTime(double T)
	{
		if (T <= StampTimes[0]) return T;
		if (T < StampTimes[1])
		{
			// Let the hull catch the first impact, then linger on the loaded wrist before the left foot lifts.
			constexpr double Pause = (StampTimes[1] - StampTimes[0]) - (ComboStomp::ImpactTimes[1] - ComboStomp::FirstImpact);
			constexpr double Catch = 0.075;
			const double SinceHit = T - StampTimes[0];
			if (SinceHit <= Catch) return T;
			if (SinceHit < Pause + ComboStomp::WeightTransfer)
				return ComboStomp::FirstImpact + FMath::Lerp(Catch, ComboStomp::WeightTransfer, Phase(SinceHit, Catch, Pause + ComboStomp::WeightTransfer));
			return T - Pause;
		}
		if (T < LastStamp) return ComboStomp::FirstImpact * Phase(T, StampTimes[1], LastStamp);
		return ComboStomp::FirstImpact + (T - LastStamp);
	}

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
		// Pick up the turn off the rear feet, then drive through the target with the hand.
		return 4.0 * Ease(T, Launch + 0.060, StrikeFront + 0.025)
			+ 19.0 * Ease(T, StrikeFront - 0.130, StrikeFront + 0.060)
			+ 7.0 * Ease(T, StrikeFront, Crash + 0.23);
	}

	FVector4d LeftArmAngles(double T, const FVector4d& PlantedAngles)
	{
		const FVector4d Coiled(-37, 80, 55, 20);
		if (T <= Launch)
		{
			// Clear the toe sideways from its actual planted pose, then draw the elbow behind the shoulder.
			const FVector4d Outside(11, 39, 17, -5);
			const FVector4d Clear = FMath::Lerp(PlantedAngles, Outside * (UE_DOUBLE_PI / 180.0), Ease(T, RaiseLeft, RaiseLeft + 0.225));
			return FMath::Lerp(Clear, Coiled * (UE_DOUBLE_PI / 180.0), Ease(T, RaiseLeft + 0.095, Launch));
		}
		const double Strike = Phase(T, StrikeStart, StrikeEnd);
		const double ShoulderLead = Ease(T, Launch + 0.075, StrikeFront - 0.028);
		const double Swing = 0.22 * ShoulderLead + 0.78 * Ease(T, StrikeStart + 0.043, StrikeFront + 0.009);
		const double Wrap = Ease(Strike, 0.42, 1.0);
		const FVector4d Open(-64, 72, 98, 55), Across(-80, 6, 88, 66);
		const FVector4d Crossed(-63, 28, 90, 3);
		const FVector4d StrikeWrap = (Crossed - Across) * Wrap;
		FVector4d Angles = Open + (Across - Open) * Swing + StrikeWrap;
		Angles += (Coiled - Open) * (1.0 - Ease(T, Launch, Launch + 0.18));
		// Leave the elbow loaded outside while the shoulder starts pulling the arm across.
		const double Trail = Ease(T, Launch, Launch + 0.065) * (1.0 - ShoulderLead);
		Angles.Y += 4.0 * Trail;
		Angles.W += 5.0 * Trail;
		const FVector4d Skid(-36.7, 35.4, 102.2, -7);
		constexpr double Release = StrikeFront - 0.041;
		if (T >= SlideEnd)
		{
			const FVector4d Withdrawn(-40.4, 58.0, 98.8, -26.1);
			if (T <= LeftReplant)
				Angles = FMath::Lerp(Skid, Withdrawn, Ease(T, SlideEnd + 0.065, LeftReplant));
			else
			{
				// Unwind the housing on one continuous fold while airborne. Match the descending
				// pose and its velocity before the planted-foot solver takes the load.
				const FVector4d Clearing(66.5, 60.5, 12.6, -39.3), Descending(68.7, 5.2, 2.6, -24.9);
				const FVector4d ClearingTangent(66.3, -46.7, -49.8, 5.05), DescentTangent(-43.1, -27.5, -13.65, 30.65);
				const double U = 2.0 * Phase(T, LeftReplant, LeftDescent);
				Angles = U <= 1.0
					? FMath::CubicInterp(Withdrawn, FVector4d(0, 0, 0, 0), Clearing, ClearingTangent, U)
					: FMath::CubicInterp(Clearing, ClearingTangent, Descending, DescentTangent, U - 1.0);
			}
		}
		else if (T > Release)
		{
			const FVector4d FollowThrough(-59.5, 21, 79.9, 36.9), Edge(-55.1, 9, 86.1, 30.5);
			const FVector4d Loaded(-30.8, 46.8, 94.3, -9);
			const FVector4d Compressed(-43.4, 46.6, 111.3, -22.5), Rebound(-44, 40.9, 105.3, -13.5);
			// Carry the extended arm out of the strike and down onto its outer rail.
			// As the hull overtakes the sliding wrist, the ground folds the elbow.
			const FVector4d CarryWrap = (FollowThrough - Across) * Ease(T, StrikeStart + 0.142, StrikeEnd + 0.006);
			Angles += (CarryWrap - StrikeWrap) * Ease(T, Release, StrikeFront + 0.050)
				+ (Edge - FollowThrough) * Ease(T, StrikeEnd - 0.017, Crash - 0.099)
				+ (Loaded - Edge) * Ease(T, Crash - 0.151, Crash + 0.015)
				+ FVector4d(4.5, -8.8, -5.8, 5.7) * Pulse(T, Crash - 0.18, Crash - 0.073, Crash - 0.005)
				+ (Compressed - Loaded) * Ease(T, Crash - 0.048, Crash + 0.061)
				+ (Rebound - Compressed) * Ease(T, Crash + 0.052, Crash + 0.175)
				+ (Skid - Rebound) * Ease(T, Crash + 0.171, Crash + 0.415);
		}
		// Keep the folded wrist scraping as the shoulder travels past it onto the brake foot.
		Angles += FVector4d(4.6, 1.6, -1.7, -10.5) * BrakeLoad(T)
			+ FVector4d(-2.9, -2.2, 4.9, -5.8) * TailSettle(T);
		return Angles * (UE_DOUBLE_PI / 180.0);
	}

	FVector LeftWristAngles(double T)
	{
		const double Strike = Phase(T, StrikeStart, StrikeEnd);
		const double Wrist = Ease(Strike, 0.43, 0.96);
		const double Hand = Ease(Strike, 0.52, 1.0);
		FVector Angles(9.0 - 3.5 * Wrist, 55.0 - 40.0 * Wrist, -10.0 - 31.0 * Hand);
		if (T > LeftReplant)
		{
			const double Unfold = Ease(T, LeftReplant + 0.04, LeftDescent - 0.08);
			Angles.X = FMath::Lerp(Angles.X, -2.0, Unfold);
			Angles.Y = FMath::Lerp(Angles.Y, 2.5, Unfold);
			Angles.Z *= 1.0 - Ease(T, LeftReplant, LeftPlanted);
		}
		return Angles * (UE_DOUBLE_PI / 180.0);
	}

	FTransform BodyPose(double T)
	{
		if (T <= LastStamp)
		{
			const FTransform Stroke = ComboStomp::BodyPose(StampSourceTime(T));
			if (T < StampTimes[1] || T >= StampTimes[1] + 0.135) return Stroke;
			FTransform Body;
			Body.Blend(ComboStomp::BodyPose(ComboStomp::ImpactTimes[1] + T - StampTimes[1]), Stroke,
				Ease(T, StampTimes[1], StampTimes[1] + 0.135));
			return Body;
		}
		const double Stamp = Pulse(T, LastStamp - 0.04, LastStamp + 0.09, LastStamp + 0.32);
		const double Coil = LaunchLoad(T, LastStamp);
		// The three planted feet stay put while the chassis loads the hind legs.
		const double RockBack = Ease(T, LastStamp + 0.22, Launch + 0.04) * (1.0 - Ease(T, Launch, Launch + 0.17));
		const double Air = Phase(T, Launch, Crash);
		double Settle = 1.0 - Ease(T, SlideEnd - 0.05, End - 0.08);
		double SupportBank = 0.0;
		double Seat = 0.0;
		if (T > SlideEnd)
		{
			// The right forefoot and hind legs lift the first side. The returned left foot
			// takes the load before it can drive its shoulder the rest of the way up.
			const double FirstLift = Ease(T, SlideEnd, LeftPlanted - 0.16);
			const double LeftPush = Ease(T, LeftPlanted + 0.055, End - 0.045);
			Settle = FMath::Lerp(Settle, 1.0 - 0.52 * FirstLift - 0.48 * LeftPush, Ease(T, SlideEnd, SlideEnd + 0.14));
			SupportBank = FirstLift * (1.0 - LeftPush);
			Seat = Pulse(T, LeftPlanted - 0.035, LeftPlanted + 0.055, LeftPlanted + 0.22);
		}
		const double Drop = Air * Air * Settle;
		const double Flight = 4.0 * Air * (1.0 - Air);
		const double Catch = Pulse(T, Crash, Crash + 0.055, Crash + 0.16);
		const double Bounce = Pulse(T, Crash + 0.045, Crash + 0.20, Crash + 0.45);
		const double Brace = Pulse(T, SlideEnd - 0.02, SlideEnd + 0.32, SlideEnd + 1.05);
		const double Brake = BrakeLoad(T);
		const double Tail = TailSettle(T);
		const double Pitch = -6.0 * Stamp + 4.0 * RockBack + 7.0 * Flight - 26.0 * Drop - 3.0 * Catch + 1.5 * Bounce - Brake - 3.5 * Tail;
		// Wind the hull over the supporting feet, then carry the left shoulder across with the sweep.
		const double ShoulderDraw = Ease(T, RaiseLeft, Launch - 0.015);
		const double Windup = ShoulderDraw * (1.0 - Ease(T, Launch + 0.10, StrikeFront + 0.020));
		const double FollowThrough = Pulse(T, StrikeFront - 0.170, StrikeFront + 0.080, Crash);
		const double ShoulderCatch = Pulse(T, StrikeEnd + 0.012, Crash - 0.044, Crash + 0.026);
		const double BellyContact = Pulse(T, Crash - 0.074, Crash + 0.012, Crash + 0.25);
		const double Roll = -8.0 * Coil - 7.0 * Windup + 8.0 * FollowThrough - 10.0 * Drop
			+ 15.0 * ShoulderCatch + 3.0 * BellyContact + 0.8 * Bounce - 4.0 * Brace + 5.0 * Brake - 6.0 * Tail
			+ 18.0 * SupportBank + 2.0 * Seat;
		// Support the shell on the collapsing arm until its underside reaches the skid plane.
		const double ArmSupport = 43.0 * Ease(T, StrikeEnd, Crash) * Settle;
		// The tail keeps moving forward and around the resisting right foot until the skid stops.
		const double Yaw = -9.0 * Coil + 5.0 * Flight - 9.0 * Windup - 6.0 * ShoulderDraw * (1.0 - Ease(T, Launch, Launch + 0.17))
			+ 10.5 * FollowThrough - 4.5 * Brake - 10.0 * Tail;
		const FTransform Lunge(FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)),
			FVector(-18.0 * Coil - 15.0 * Drop - 11.0 * Brace,
				-10.0 * Coil - 82.0 * RockBack + 32.0 * Drop, -22.0 * Stamp - 25.0 * Coil - 10.0 * RockBack
				+ 88.0 * Flight - 179.0 * Drop + ArmSupport - 2.0 * Catch + 3.0 * Bounce)
			+ FVector(-18.0, 13.0, 0.1) * Brake + FVector(-13.0, 37.0, 6.0) * Tail
			+ FVector(-19.0, -5.0, 0.0) * SupportBank + FVector(6.0, 2.0, -8.0) * Seat);
		if (T >= LastStamp + 0.34) return Lunge;
		// Carry the third impact into the coil while its right foot is still taking the load.
		const double CatchPhase = Phase(T, LastStamp, LastStamp + 0.18);
		const double CatchTime = ComboStomp::FirstImpact + 0.09 * CatchPhase * (2.0 - CatchPhase);
		FTransform Body;
		Body.Blend(ComboStomp::BodyPose(CatchTime), Lunge, Ease(T, LastStamp, LastStamp + 0.34));
		return Body;
	}

	FVector Foot(int32 Side, double T, const FVector& Ground)
	{
		if (T < Launch) return Ground;
		const double Z = Ground.Z;
		if (Side == 1)
		{
			FVector Plant = GetStompToeTip(1);
			Plant.Z = Z;
			FVector P = FMath::Lerp(Plant, FVector(-285, 251, Z), Ease(T, Launch, Launch + 0.49));
			P.Z += 105.0 * Ease(T, Launch, Launch + 0.29) * (1.0 - Ease(T, Crash - 0.13, Crash + 0.08));
			P.Z -= 3.0 * BrakeLoad(T);
			return FMath::Lerp(P, Ground, RightRecoveryStep(T))
				+ FVector::UpVector * (44.0 * Pulse(T, RightRelease, RightRelease + 0.18, RightPlanted));
		}
		if (Side == 0)
		{
			// The rig owns the swinging hand until recovery. Its last world-space
			// contact is the start of the step back to this locomotion target.
			return Ground;
		}
		// Both hind legs finish driving before they trail the airborne hull.
		// Loading the left forearm kicks the opposite rear foot up before it drops into the skid.
		const double Land = Side == 3 ? Crash + 0.13 : Crash + 0.23;
		const double Unweight = Side == 3 ? 125.0 * Pulse(T, Crash - 0.13, Crash + 0.075, Crash + 0.37) : 0.0;
		// Keep a hind support on the ground throughout the left arm's return.
		const double Gather = SlideEnd + (Side == 3 ? 0.23 : 0.64);
		const double Reach = Ease(T, Launch, Launch + 0.37) * (1.0 - Ease(T, Gather, Gather + 0.38));
		return Ground + FVector(0.0, -96.0 * Reach, 98.0 * Pulse(T, Launch + 0.055, Launch + 0.38, Land) + Unweight
			+ 35.0 * Pulse(T, Gather, Gather + 0.17, Gather + 0.38));
	}

	double HingeFold(int32 Side, double T)
	{
		const double Drive = Side == 0 ? 0.0 : 13.0 * LaunchLoad(T, LastStamp);
		const double LastPush = Side == 1 ? 9.0 * Pulse(T, Launch - 0.055, Launch + 0.065, Launch + 0.18) : 0.0;
		const double Impact = (Side < 2 ? 16.0 : 8.0) * Pulse(T, Crash - 0.01, Crash + 0.07, Crash + 0.32);
		const double BrakeFold = Side == 1 ? 16.0 * BrakeLoad(T) + 7.0 * TailSettle(T) : 0.0;
		return Drive + LastPush + Impact + BrakeFold;
	}
}
