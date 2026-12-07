// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"

namespace Ter::MuleRig::HeavyPlant
{
	namespace
	{
		constexpr double RightRelease = Impact + 0.32;
		constexpr double RightPlanted = Impact + 0.64;
		constexpr double LeftPlanted = End - 0.08;
		constexpr double TopPitch = 60.0;
		constexpr double TouchPitch = -3.0;
		constexpr double LoadedPitch = -6.0;
		constexpr double LoadedSink = 34.0;
		constexpr double ContactHeight = -12.0;
		constexpr double HindLegRise = 135.0;

		FVector PelvisTravel(double Degrees)
		{
			const FVector PivotToPelvis(0.0, 145.0, 75.0);
			return FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Degrees)).RotateVector(PivotToPelvis) - PivotToPelvis;
		}

		const double LoadedHeight = PelvisTravel(LoadedPitch).Z - LoadedSink;
		const double TopHeight = PelvisTravel(TopPitch).Z + HindLegRise;
		constexpr double LoadedForward = 40.0;
		constexpr double LaunchForward = 88.0;
		constexpr double RearSetback = 36.0;
		const double RearSupport = PelvisTravel(TopPitch).Y - RearSetback;
		const double ContactForwardCorrection = 2.0 - PelvisTravel(TouchPitch).Y;

		constexpr double RiseTime = Apex - ToeOff;
		constexpr double FallTime = Impact - Apex;
		constexpr double DriveTime = ToeOff - Loaded;
		// The chassis begins coasting while the front legs finish pushing through the planted soles.
		const double FrontToeRelease = LegPoseTime(FrontPushEnd);
		const double HalfGravity = (TopHeight - ContactHeight) / (FallTime * FallTime);
		const double ReleaseHeight = TopHeight - HalfGravity * RiseTime * RiseTime;
		// Match the velocity at the end of the planted drive to the start of the ballistic arc.
		const double PushPower = 2.0 * HalfGravity * RiseTime * DriveTime / (ReleaseHeight - LoadedHeight);

		double RiseAndFallPitch(double Time)
		{
			constexpr double ReleasePitch = 32.0;
			// One continuous rotation through all three poses, with zero angular speed at the apex.
			constexpr double RiseCurve = (TopPitch - ReleasePitch) / (RiseTime * RiseTime);
			constexpr double FallCurve = (TopPitch - TouchPitch) / (FallTime * FallTime);
			constexpr double Cubic = (FallCurve - RiseCurve) / (RiseTime + FallTime);
			constexpr double Quadratic = RiseCurve + Cubic * RiseTime;
			if (Time < Loaded) return LoadedPitch * FMath::SmoothStep(0.0, Loaded, Time);
			if (Time < ToeOff)
			{
				constexpr double LaunchSpeed = RiseTime * (2.0 * Quadratic - 3.0 * Cubic * RiseTime);
				return FMath::CubicInterp(LoadedPitch, 0.0, ReleasePitch, LaunchSpeed * DriveTime, (Time - Loaded) / DriveTime);
			}
			const double FromApex = FMath::Min(Time, Impact) - Apex;
			return TopPitch - FromApex * FromApex * (Quadratic + Cubic * FromApex);
		}

		double FrontSwingTime(double Time)
		{
			if (Time <= ArmApex || Time >= Impact) return Time;
			constexpr double Duration = Impact - ArmApex;
			const double Phase = (Time - ArmApex) / Duration;
			// Let the extended arms trail the descending chassis, then catch up at the authored contact.
			return Time - 0.60 * Duration * Phase * (1.0 - Phase);
		}

		double CatchLoad(double Time)
		{
			// The small hinges reach peak load before the chassis bottoms out.
			return FMath::SmoothStep(Impact, Impact + 0.065, Time)
				* (1.0 - FMath::SmoothStep(Impact + 0.065, RightRelease, Time));
		}
	}

	double Replant(int32 Index, double Time)
	{
		return Index == 1 ? FMath::SmoothStep(RightRelease, RightPlanted, Time)
			: FMath::SmoothStep(RightPlanted, LeftPlanted, Time);
	}

	double MotionTime(double Playback)
	{
		if (Playback <= Loaded) return Playback;
		constexpr double FastRelease = Loaded + DriveTime * 0.5;
		if (Playback <= FastRelease) return Loaded + 2.0 * (Playback - Loaded);
		// Integrate a rate that decreases from double speed at toe-off to normal at the apex.
		constexpr double Coast = RiseTime / 1.5;
		// Spread the extra time across the crest. The clock keeps moving and is back at full rate before impact.
		constexpr double CrestWindow = 0.135 + ApexExtension;
		const double Crest = FMath::SmoothStep(ApexPlayback - CrestWindow, ApexPlayback + CrestWindow, Playback);
		const double AirTime = Playback - FastRelease - 2.0 * ApexExtension * Crest;
		if (AirTime < Coast) return ToeOff + AirTime * (2.0 - 0.5 * AirTime / Coast);
		return Apex + (AirTime - Coast);
	}

	double LegPoseTime(double AttackTime)
	{
		if (AttackTime <= Loaded || AttackTime >= Apex) return AttackTime;
		if (AttackTime <= ToeOff) return Loaded + (AttackTime - Loaded) * GroundDriveRate;
		return FMath::CubicInterp(Release, GroundDriveRate * RiseTime, Apex, RiseTime, (AttackTime - ToeOff) / RiseTime);
	}

	double RiseTimeAtHeight(double HeightFraction)
	{
		const double Height = FMath::Clamp(HeightFraction, 0.0, 1.0);
		const double Stroke = TopHeight - LoadedHeight;
		if (Height * Stroke < ReleaseHeight - LoadedHeight)
			return Loaded + DriveTime * FMath::Pow(Height * Stroke / (ReleaseHeight - LoadedHeight), 1.0 / PushPower);
		return Apex - FMath::Sqrt((1.0 - Height) * Stroke / HalfGravity);
	}

	FTransform BodyPose(double Time)
	{
		const double FromApex = FMath::Min(Time, Impact) - Apex;
		const double Drop = Time > Apex ? FMath::Square(FromApex / FallTime) : 0.0;
		const double ArcPitch = RiseAndFallPitch(Time);
		const FVector Arc = PelvisTravel(ArcPitch);
		double ForwardTravel;
		double Height = TopHeight - HalfGravity * FromApex * FromApex;
		if (Time < Loaded)
		{
			const double Preload = FMath::SmoothStep(0.0, Loaded, Time);
			ForwardTravel = LoadedForward * Preload;
			Height = Arc.Z - LoadedSink * Preload;
		}
		else if (Time < FrontPushEnd)
		{
			ForwardTravel = FMath::Lerp(LoadedForward, LaunchForward, FMath::SmoothStep(Loaded, FrontPushEnd, Time));
			if (Time < ToeOff) Height = FMath::Lerp(LoadedHeight, ReleaseHeight, FMath::Pow((Time - Loaded) / DriveTime, PushPower));
		}
		else if (Time < Apex) ForwardTravel = FMath::Lerp(LaunchForward, RearSupport, FMath::SmoothStep(FrontPushEnd, Apex, Time));
		// Keep the hips closer to the planted rear ankles at full height, leaving both knees room to bend.
		else ForwardTravel = Arc.Y + ContactForwardCorrection * Drop - RearSetback * (1.0 - FMath::SmoothStep(Apex, Impact, Time));

		// The front plate carries velocity through contact. Its lowest pose follows the toes by 145 ms.
		const double Catch = 1.0 - FMath::Square(1.0 - FMath::Clamp((Time - Impact) / 0.145, 0.0, 1.0));
		const double Recoil = FMath::SmoothStep(Impact + 0.145, Impact + 0.37, Time);
		const double Dampen = FMath::SmoothStep(Impact + 0.37, Impact + 0.52, Time);
		const double Stand = 1.0 - FMath::SmoothStep(Impact + 0.52, End, Time);
		const double Pitch = (ArcPitch - 10.0 * Catch + 11.0 * Recoil - 2.0 * Dampen) * Stand;
		const double Y = (ForwardTravel + 22.0 * Catch - 16.0 * Recoil + 2.0 * Dampen) * Stand;
		const double Z = (Height - 29.0 * Catch + 27.0 * Recoil - 5.0 * Dampen) * Stand;

		// The opposite planted front takes a little more load as each toe steps back out.
		const double Right = Replant(1, Time);
		const double Left = Replant(0, Time);
		const double Support = 4.0 * (Right * (1.0 - Right) - Left * (1.0 - Left));
		const FQuat Rotation = FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Pitch))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(2.0 * Support));
		return FTransform(Rotation, FVector(7.0 * Support, Y, Z));
	}

	FVector ImpactTip(int32 Index)
	{
		return GetStompToeTip(Index) + FVector(0.0, 25.0, 0.0);
	}

	FVector ToeTarget(int32 Index, double Time, const FVector& Entry, const FVector& Rest)
	{
		if (Index >= 2 || Time <= FrontToeRelease) return Entry;
		const FVector Contact = ImpactTip(Index);
		if (Time < Impact)
		{
			// The arms leave the floor extended, then follow through past the apex of the heavier chassis.
			const double SwingTime = FrontSwingTime(Time);
			double T = FMath::Clamp((SwingTime - FrontToeRelease) / (ArmApex - FrontToeRelease), 0.0, 1.0);
			// Ease out of ground contact with zero toe velocity before taking up the weight of the forearm.
			const double Unroll = FMath::Min(T / 0.075, 1.0);
			T *= Unroll * (2.0 - Unroll);
			const double Lift = FMath::CubicInterp(0.0, 0.58, 1.0, 0.0, T);
			// Reach up in front of each shoulder so the forearm opens without drawing the elbow against the chest.
			const FVector Top = Rest + FVector(Index == 0 ? 21.0 : -21.0, 78.0, 460.0 + HindLegRise);
			FVector Tip = FMath::Lerp(Entry, Top, Lift);
			Tip.Y -= 5.0 * (4.0 * Lift * (1.0 - Lift));
			const double Gather = FMath::SmoothStep(ArmApex, Impact - 0.035, SwingTime);
			Tip.X = FMath::Lerp(Tip.X, Contact.X, Gather);
			Tip.Y = FMath::Lerp(Tip.Y, Contact.Y, Gather);
			const double DropTime = FMath::Clamp((SwingTime - ArmApex) / (Impact - ArmApex), 0.0, 1.0);
			// Carry the forearms around the shoulders on the downswing, then bring them over their ground contacts.
			const double Arc = 4.0 * DropTime * (1.0 - DropTime);
			Tip.Y += 155.0 * DropTime * FMath::Square(Arc);
			// The shoulder leads the lift. Reach overhead with the forearm last, then fold back into the strike.
			const double OverheadReach = FMath::SmoothStep(Release + 0.14, ArmApex, SwingTime) * (1.0 - Gather);
			// Carry the opening swing with the chassis, then drive the forearms down into contact.
			const double Drive = FMath::SmoothStep(0.20, 0.75, DropTime);
			const double Drop = FMath::Square(DropTime) * FMath::Lerp(1.0, DropTime, Drive);
			Tip.Z = FMath::Lerp(Tip.Z, Contact.Z, Drop) + 120.0 * OverheadReach;
			return Tip;
		}

		const double Step = Replant(Index, Time);
		FVector Tip = FMath::Lerp(Contact, Rest, Step);
		Tip.Z += 36.0 * 4.0 * Step * (1.0 - Step);
		return Tip;
	}

	double AnkleLoad(double Time, int32 Index)
	{
		if (Index >= 2)
		{
			return 0.85 * FMath::SmoothStep(0.0, Release, Time)
				* (1.0 - FMath::SmoothStep(Apex, Impact + 0.18, Time));
		}
		// Keep pressure at the front ankles until the planted arms actually drive the chassis up.
		if (Time <= Loaded) return 0.95 * FMath::SmoothStep(0.0, Loaded, Time);
		if (Time < Release) return 0.95 * (1.0 - FMath::Pow((Time - Loaded) / (Release - Loaded), PushPower));
		return CatchLoad(Time);
	}

	double FootFold(double Time, int32 Index)
	{
		if (Index >= 2) return 0.24 * AnkleLoad(Time, Index);
		const double Lift = FMath::SmoothStep(FrontToeRelease, ArmApex, Time) * (1.0 - FMath::SmoothStep(ArmApex, Impact, FrontSwingTime(Time)));
		const double Step = Replant(Index, Time);
		return -0.36 * Lift + 0.62 * CatchLoad(Time) - 0.72 * Step * (1.0 - Step);
	}
}
