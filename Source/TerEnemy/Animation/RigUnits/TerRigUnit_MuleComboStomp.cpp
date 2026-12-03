#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"

namespace Ter::MuleRig::ComboStomp
{
	static constexpr double Downstroke(int32 Beat)
	{
		return Beat == Finisher ? 0.18 : (IsRight(Beat) ? 0.15 : 0.14);
	}

	static int32 CurrentBeat(double T)
	{
		for (int32 Beat = 0; Beat < Finisher; ++Beat)
			if (T < ImpactTimes[Beat]) return Beat;
		return Finisher;
	}
	static constexpr double WeightTransfer = 0.105;
	static constexpr double Depth = 28.0;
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
		const double Apex = Impact - Downstroke(Beat);
		if (T <= Start || T >= Impact) return 0.0;
		if (T < Apex) return FMath::SmoothStep(Start, Apex, T);
		const double U = (T - Apex) / Downstroke(Beat);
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

	double RightArmLoad(double T)
	{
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
		const double SwingWeight = Swing(T, Beat);
		const double Lift = (Beat == Finisher ? 2.2 : 1.55) * SwingWeight;
		const double Side = IsRight(Beat) ? 1.0 : -1.0;
		const double Last = T - HeavyImpact;
		double Impact = 1.65 * Effort(Last, -0.035, 0.11, 0.32);
		for (int32 Light = 0; Light < Finisher; ++Light)
			Impact += Effort(T - ImpactTimes[Light], -0.055, 0.065, 0.24);
		// Tip the load onto the opposite front foot before releasing the striking foot.
		const double Support = Side * Effort(T - Start, 0.0, Beat == Finisher ? 0.11 : 0.09, ImpactTimes[Beat] - Start);
		const double Fall = 1.0 - FMath::SmoothStep(1.77, 2.69, Last);
		const double Stuck = FMath::SmoothStep(0.0, 0.10, Last) * Fall;
		// Both pulls start in the hinges. The hull takes up the slack a few frames later.
		const double Catch = Effort(Last, 0.39, 0.56, 0.86);
		const double Brace = Effort(Last, 1.03, 1.35, 1.81);
		const double Pull = (21.0 * FMath::SmoothStep(1.04, 1.41, Last)
			+ 46.0 * FMath::SmoothStep(Release + 0.055, 1.84, Last)) * Fall;
		const double Recoil = Effort(Last, Release, 1.76, 2.02);
		const double Replant = Effort(Last, 2.22, RightPlanted + 0.10, End - HeavyImpact);
		const double Pitch = 7.0 * Lift - 5.0 * Impact - 4.0 * Stuck - 2.0 * Catch + 3.0 * Brace + 4.0 * Recoil;
		const double Roll = 5.0 * Side * Lift - 4.5 * Stuck + 2.8 * Support - 2.0 * Catch - 3.0 * Replant;
		const double OpenShoulder = Beat == Finisher ? SwingWeight : 0.0;
		return FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(6.5 * OpenShoulder))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(Roll)),
			FVector(19.0 * Support + 14.0 * OpenShoulder - 4.0 * Catch + 8.0 * Brace - 16.0 * Replant,
				-5.0 * FMath::Abs(Support) - 8.0 * Brace - 11.0 * Recoil + 4.0 * Replant,
				9.0 * Lift - 13.0 * FMath::Abs(SupportLoad(T)) - 13.0 * Impact - 8.0 * Stuck
					+ 12.0 * Catch + 8.0 * Brace + Pull - 5.0 * Replant));
	}
}

FRigUnit_MuleComboStompFoot_Execute()
{
	using namespace Ter::MuleRig::ComboStomp;
	Result = Grounded;
	if (Time < 0.0 || Time >= End) return;
	const double Start = bRight ? 0.0 : ImpactTimes[0];
	const int32 FirstBeat = bRight ? 0 : 1;
	const int32 Beat = CurrentBeat(Time);
	const double ActiveSwing = IsRight(Beat) == bRight ? Swing(Time, Beat) : 0.0;
	const double Last = Time - HeavyImpact;
	const double ReturnStart = bRight ? Clear : RightPlanted;
	const double ReturnEnd = bRight ? RightPlanted : End - HeavyImpact;
	const double Return = FMath::SmoothStep(ReturnStart, ReturnEnd, Last);
	const double Reach = FMath::SmoothStep(Start + WeightTransfer, ImpactTimes[FirstBeat] - Downstroke(FirstBeat), Time) * (1.0 - Return);
	double Height = (Beat == Finisher ? 295.0 : 202.0) * ActiveSwing;
	double SideOffset = 0.0;
	if (bRight)
	{
		const double FinalSwing = Beat == Finisher ? ActiveSwing : 0.0;
		SideOffset = -172.0 * FinalSwing;
		// Match surface entry speed, then lose speed continuously to soil resistance.
		constexpr double SinkDuration = 3.0 * Depth * Downstroke(Finisher) / (295.0 * 0.5);
		const double Soil = 1.0 - FMath::Clamp(Last / SinkDuration, 0.0, 1.0);
		const double Freed = 0.74 * FMath::SmoothStep(Release, Release + 0.16, Last)
			+ 0.26 * FMath::SmoothStep(Release + 0.055, Clear, Last);
		Height += (76.0 * Freed - Depth * (1.0 - Soil * Soil * Soil)) * (1.0 - Return);
		SideOffset -= 12.0 * Effort(Last, Clear, 2.05, RightPlanted);
	}
	else Height += 35.0 * Effort(Last, ReturnStart, ReturnStart + 0.21, ReturnEnd);
	Result.SetLocation(FMath::Lerp(Grounded.GetLocation(), Contact, Reach) + FVector(SideOffset, 0.0, Height));
}
