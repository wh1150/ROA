#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerMuleSweep.h"

namespace Ter::MuleRig::ComboStomp
{
	static constexpr double Downstroke(int32 Beat)
	{
		return Beat == Finisher ? 0.22 : (IsRight(Beat) ? 0.19 : 0.155);
	}

	static int32 CurrentBeat(double T)
	{
		for (int32 Beat = 0; Beat < Finisher; ++Beat)
			if (T < ImpactTimes[Beat]) return Beat;
		return Finisher;
	}
	static constexpr double Depth = 28.0;
	static constexpr double FinisherHeight = 525.0;
	// Times from the heavy impact. Horizontal recovery starts only once the tip clears the soil.
	static constexpr double Release = 1.56;
	static constexpr double Clear = 1.81;
	static constexpr double RightPlanted = 2.40;

	static double Effort(double T, double Start, double Peak, double Finish)
	{
		return FMath::SmoothStep(Start, Peak, T) * (1.0 - FMath::SmoothStep(Peak, Finish, T));
	}

	static double Swing(double T, int32 Beat)
	{
		const double Start = (Beat == 0 ? 0.0 : ImpactTimes[Beat - 1]) + WeightTransfer;
		const double Impact = ImpactTimes[Beat];
		const double DropStart = Impact - Downstroke(Beat);
		if (T <= Start || T >= Impact) return 0.0;
		if (T < DropStart)
		{
			// The wrist keeps climbing after the shoulder starts driving forward.
			if (Beat == Finisher)
				return 0.78 * FMath::SmoothStep(Start, DropStart, T)
					+ 0.22 * FMath::SmoothStep(DropStart - 0.15, DropStart, T);
			return FMath::SmoothStep(Start, DropStart, T);
		}
		const double U = (T - DropStart) / Downstroke(Beat);
		// The heavy toe enters the ground with the same velocity as the penetration curve.
		return 1.0 - U * U * (Beat == Finisher ? 2.5 - 1.5 * U : 1.0);
	}

	double SupportLoad(double T)
	{
		// Positive loads the front-left/rear-right diagonal, negative the other pair.
		if (T < 0.0 || T >= HeavyImpact) return 0.0;
		const int32 Beat = CurrentBeat(T);
		const double Local = T - (Beat == 0 ? 0.0 : ImpactTimes[Beat - 1]);
		const double Duration = ImpactTimes[Beat] - (Beat == 0 ? 0.0 : ImpactTimes[Beat - 1]);
		// The previous strike catches the hull. Keep that diagonal loaded into the next lift.
		const double Load = FMath::SmoothStep(0.0, 0.085, Local) * (1.0 - FMath::SmoothStep(0.24, Duration, Local));
		return (IsRight(Beat) ? 1.0 : -1.0) * Load;
	}

	FVector RearFootOffset(int32 FootIndex, double T)
	{
		if (T < 0.0 || T >= HeavyImpact) return FVector::ZeroVector;
		const int32 Beat = CurrentBeat(T);
		const bool bLeft = FootIndex == 2;
		if (bLeft != IsRight(Beat)) return FVector::ZeroVector;
		// Unload the diagonal beside the attacking hand. Replant before impact so both hind legs can catch it.
		const double Start = Beat == 0 ? 0.0 : ImpactTimes[Beat - 1];
		const double Impact = ImpactTimes[Beat];
		const double Kick = Effort(T, Start + 0.065, Impact - Downstroke(Beat) - 0.015, Impact - 0.025);
		const double Scale = Beat == Finisher ? 1.45 : (bLeft ? 1.0 : 0.90);
		return Scale * FVector((bLeft ? 33.0 : -33.0) * Kick * Kick, -72.0 * Kick * Kick, 90.0 * Kick);
	}

	double RightArmLoad(double T)
	{
		if (T < ImpactTimes[1])
		{
			// The shoulder catches the chassis first; the planted wrist folds under it a little later.
			return 0.38 * Effort(T - FirstImpact, 0.035, 0.145, 0.43);
		}
		const double S = T - HeavyImpact;
		if (S <= 0.0 || S >= 1.85) return 0.0;
		const double First = Effort(S, 0.28, 0.47, 0.79);
		const double Second = FMath::SmoothStep(0.89, 1.17, S) * (1.0 - FMath::SmoothStep(Release, 1.85, S));
		return 0.32 * Effort(S, 0.0, 0.075, 0.24) + 0.73 * First + Second;
	}

	FTransform BodyPose(double T)
	{
		const int32 Beat = CurrentBeat(T);
		const double Start = Beat == 0 ? 0.0 : ImpactTimes[Beat - 1];
		const double Side = IsRight(Beat) ? 1.0 : -1.0;
		const double Last = T - HeavyImpact;
		const double First = T - FirstImpact;
		const double Second = T - ImpactTimes[1];
		// Drive from the rear support. The shoulder reverses before the raised hand starts down.
		const double UntilHit = T - ImpactTimes[Beat];
		const double Wind = FMath::SmoothStep(Start + 0.045, ImpactTimes[Beat] - Downstroke(Beat) - 0.075, T)
			* (1.0 - FMath::SmoothStep(-Downstroke(Beat) - 0.07, -0.015, UntilHit));
		const double Lift = (Beat == Finisher ? 1.42 : (IsRight(Beat) ? 1.0 : 0.83)) * Wind;
		const double Low = FMath::SmoothStep(-0.12, 0.105, First) * (1.0 - FMath::SmoothStep(0.025, 0.30, Second));
		const double RightCatch = FMath::SmoothStep(-0.04, 0.10, First) * (1.0 - FMath::SmoothStep(-0.11, 0.09, Second));
		const double FirstHit = Effort(First, -0.16, 0.085, 0.27);
		const double LeftHit = Effort(Second, -0.13, 0.08, 0.29);
		const double Drive = Effort(Last, -0.22, 0.10, 0.38);
		const double Slam = FirstHit + 0.88 * LeftHit + 1.3 * Drive;
		// Tip the load onto the opposite front foot before releasing the striking foot.
		const double Support = Side * Effort(T - Start, 0.0, Beat == Finisher ? 0.11 : 0.09, ImpactTimes[Beat] - Start);
		const double Fall = 1.0 - FMath::SmoothStep(1.77, 2.69, Last);
		const double Stuck = FMath::SmoothStep(0.0, 0.10, Last) * Fall;
		// Both pulls start in the hinges. The hull takes up the slack a few frames later.
		const double Catch = Effort(Last, 0.39, 0.56, 0.86);
		const double Brace = Effort(Last, 1.03, 1.35, 1.81);
		const double Pull = (21.0 * FMath::SmoothStep(1.04, 1.41, Last)
			+ 84.0 * FMath::SmoothStep(Release + 0.055, 1.84, Last)) * Fall;
		const double Recoil = Effort(Last, Release, 1.76, 2.02);
		const double Replant = Effort(Last, 2.22, RightPlanted + 0.10, End - HeavyImpact);
		const double Pitch = 25.0 * Lift - 4.0 * Low - 13.0 * Slam
			- 4.0 * Stuck - 2.0 * Catch + 3.0 * Brace + 13.0 * Recoil;
		const double Roll = 14.0 * Side * Lift + 2.0 * Support - 7.5 * RightCatch + 7.0 * LeftHit
			- 7.0 * Drive - 4.5 * Stuck - 2.0 * Catch - 3.0 * Replant;
		const double Yaw = 17.0 * Side * Lift - 7.0 * FirstHit + 7.0 * LeftHit - 9.0 * Drive;
		return FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)),
			FVector(14.0 * Support + 30.0 * Side * Lift - 14.0 * RightCatch - 4.0 * Catch + 8.0 * Brace - 16.0 * Replant,
				12.0 * Low - 48.0 * Lift + 47.0 * Slam - 8.0 * Brace - 44.0 * Recoil + 4.0 * Replant,
				61.0 * Lift - 18.0 * FMath::Abs(SupportLoad(T)) - 14.0 * Low - 38.0 * Slam - 8.0 * Stuck
					+ 12.0 * Catch + 8.0 * Brace + Pull - 5.0 * Replant));
	}
}

FRigUnit_MuleComboStompFoot_Execute()
{
	using namespace Ter::MuleRig::ComboStomp;
	Result = Grounded;
	namespace Sweep = Ter::MuleRig::Sweep;
	if (SweepTime >= Sweep::Launch) return;
	if (SweepTime >= Sweep::LastStamp)
	{
		Result.SetLocation(Contact);
		return;
	}
	const double T = SweepTime >= 0.0 ? Sweep::StampSourceTime(SweepTime) : Time;
	if (T < 0.0 || T >= End) return;
	const double Start = bRight ? 0.0 : ImpactTimes[0];
	const int32 FirstBeat = bRight ? 0 : 1;
	const int32 Beat = CurrentBeat(T);
	const double ActiveSwing = IsRight(Beat) == bRight ? Swing(T, Beat) : 0.0;
	const double Last = T - HeavyImpact;
	const double ReturnStart = bRight ? Clear : RightPlanted;
	const double ReturnEnd = bRight ? RightPlanted : End - HeavyImpact;
	const double Return = FMath::SmoothStep(ReturnStart, ReturnEnd, Last);
	const double Reach = FMath::SmoothStep(Start + WeightTransfer, ImpactTimes[FirstBeat] - Downstroke(FirstBeat), T) * (1.0 - Return);
	double Height = (Beat == Finisher ? FinisherHeight : (bRight ? 340.0 : 310.0)) * ActiveSwing;
	// Cock the wrist outside and behind the shoulder. Remove the horizontal sweep before the toe hits.
	const double Arc = ActiveSwing * ActiveSwing;
	double SideOffset = (bRight ? (Beat == Finisher ? -208.0 : -122.0) : 118.0) * Arc;
	const double Backswing = (Beat == Finisher ? -105.0 : -69.0) * Arc;
	if (bRight)
	{
		// Match surface entry speed, then lose speed continuously to soil resistance.
		constexpr double SinkDuration = 3.0 * Depth * Downstroke(Finisher) / (FinisherHeight * 0.5);
		const double Soil = 1.0 - FMath::Clamp(Last / SinkDuration, 0.0, 1.0);
		const double Freed = 0.74 * FMath::SmoothStep(Release, Release + 0.16, Last)
			+ 0.26 * FMath::SmoothStep(Release + 0.055, Clear, Last);
		Height += (200.0 * Freed - Depth * (1.0 - Soil * Soil * Soil)) * (1.0 - Return);
		SideOffset -= 56.0 * Effort(Last, Release + 0.075, 1.87, RightPlanted);
	}
	else Height += 35.0 * Effort(Last, ReturnStart, ReturnStart + 0.21, ReturnEnd);
	// Both feet have reached their strike contacts when the sweep repeats the right stroke.
	const FVector From = SweepTime >= Sweep::StampTimes[1] ? Contact : Grounded.GetLocation();
	Result.SetLocation(FMath::Lerp(From, Contact, Reach) + FVector(SideOffset, Backswing, Height));
}
