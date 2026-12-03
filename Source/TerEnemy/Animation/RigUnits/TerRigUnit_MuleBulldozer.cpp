#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Rigs/RigHierarchy.h"

namespace Ter::MuleRig
{
	static FTransform ReferenceBody()
	{
		// Blender manual reference, 2026-11-30. Raise the complete pose 21.45cm so the arm plate rests on the floor.
		return FTransform(FQuat(-0.246355355, -0.008147055, 0.010439090, 0.969089210).GetNormalized(), FVector(-1.250991, 1.566566, -41.548645));
	}

	static const FTransform& TouchdownBody()
	{
		// Lift the chassis about the closed bar. Both asymmetric contact points stay on their bearings.
		static const FTransform Pose = []()
		{
			const FVector Left = GetBulldozerToeTip(0);
			const FVector Pivot = Left - FVector(0, -78.300017, 326.685997);
			const FQuat Lift((GetBulldozerToeTip(1) - Left).GetSafeNormal(), FMath::DegreesToRadians(25.0));
			const FTransform Body = ReferenceBody();
			return FTransform(Lift * Body.GetRotation(), Pivot + Lift.RotateVector(Body.GetLocation() - Pivot));
		}();
		return Pose;
	}

	static double RecoveryEase(const double T)
	{
		const double A = FMath::Clamp(T, 0.0, 1.0);
		return A * A * A * (A * (A * 6.0 - 15.0) + 10.0);
	}

	static FTransform SlideBody()
	{
		// Blender frame 40, 2026-12-01. Lower the whole captured pose 117.751907cm to ground its lowest plate.
		return FTransform(FQuat(-0.029957682, -0.005684827, 0.011959593, 0.999463558).GetNormalized(), FVector(-1.250991, 1.566536, -159.300552));
	}

	double GetBulldozerSlideWeight(const double Progress)
	{
		return FMath::SmoothStep(0.0, 0.55, Progress);
	}

	double GetBulldozerDashDistanceAlpha(const double Progress)
	{
		// Integrate a single thrust up to peak speed, then coast to rest.
		constexpr double Release = 0.36;
		const double T = FMath::Clamp(Progress, 0.0, 1.0);
		return T < Release ? T * T / Release : 1.0 - FMath::Square(1.0 - T) / (1.0 - Release);
	}

	FVector4d GetBulldozerSlideRearAngles(const int32 RearIndex)
	{
		return (RearIndex == 0 ? FVector4d(60.374301, 0.0, 19.691501, 97.253201)
			: FVector4d(-51.277496, 0.0, -20.187402, -84.728683)) * (UE_DOUBLE_PI / 180.0);
	}

	FVector GetBulldozerReboundPose(const double Progress, const double FrontReleaseProgress)
	{
		const double T = FMath::Clamp(Progress, 0.0, 1.0);
		// Foot release only changes the arm timeline; Z keeps the original body clock unchanged.
		const double Release = FMath::Clamp(FrontReleaseProgress, 0.16, 1.0);
		const double LiftEnd = FMath::Min(Release + 0.08 / 0.9, 1.0);
		// Complete the bar on the ascent, then carry it rigidly with the chest through the fall.
		const double Closure = FMath::SmoothStep(LiftEnd, FMath::Max(LiftEnd + 0.01, 0.5), T);
		const double Lift = FMath::SmoothStep(Release, LiftEnd, T) * (1.0 - Closure);
		return FVector(Closure, Lift, -2.0 - T);
	}

	FVector GetBulldozerImpactPose(const double Seconds)
	{
		return FVector(1, 0, -4.0 - FMath::Clamp(Seconds / (0.5 / 1.3), 0.0, 1.0));
	}

	FVector GetBulldozerRecoveryPose(const double Progress)
	{
		return FVector(1, 0, -6.0 - FMath::Clamp(Progress, 0.0, 1.0));
	}

	double GetBulldozerRecoveryStep(const int32 Side, const double Progress)
	{
		return FMath::Clamp((Progress - (Side == 1 ? 0.0 : LeftRelease)) / (Side == 1 ? RightPlant : 1.0 - LeftRelease), 0.0, 1.0);
	}

	FVector2D GetBulldozerRecoveryFootAngles(const int32 Side)
	{
		return FVector2D(20.0, 25.0) * (Side == 0 ? -1.0 : 1.0) * (UE_DOUBLE_PI / 180.0);
	}

	FVector GetBulldozerRecoveryContact(const int32 Side)
	{
		return Side == 0 ? FVector(138.985321, 267.323639, 7.405772) : FVector(-138.985123, 267.323761, 7.405772);
	}

	FTransform GetBulldozerPreparationBody(const double Alpha)
	{
		const FTransform Loaded(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-10.0)), FVector(0, 18, -28));
		FTransform Result;
		Result.Blend(FTransform::Identity, Loaded, FMath::SmoothStep(0.0, 1.0, Alpha));
		return Result;
	}

	FTransform GetBulldozerBodyPose(const FVector& Pose)
	{
		FTransform Result;
		if (Pose.Z <= -6.0)
		{
			const double Progress = FMath::Clamp(-Pose.Z - 6.0, 0.0, 1.0);
			const FTransform Slide = SlideBody();
			const FVector Pelvis(0, -78.300017, 326.685997);
			// Rotate the chassis about the loaded shoulder axle. The left arm counter-rotates
			// on that same bearing, keeping its entire crossed forearm stationary.
			const FVector LocalPivot = GetFrontShoulderPivotRest(0) - Pelvis;
			const FVector FixedPivot = Slide.TransformPosition(LocalPivot);
			auto LeftBrace = [&](double Weight)
			{
				const FQuat Rotation = Slide.GetRotation() * FQuat(GetFrontShoulderAxisRest(0), LeftBraceAngle * Weight);
				return FTransform(Rotation, FixedPivot - Rotation.RotateVector(LocalPivot));
			};
			if (Progress <= LeftRelease) return LeftBrace(RecoveryEase(Progress / RightPlant));
			const FTransform RightSupport = LeftBrace(1.0);
			{
				const double Stand = RecoveryEase((Progress - LeftRelease) / (1.0 - LeftRelease));
				const FVector Hip = GetFrontShoulderPivotRest(1);
				const FVector SupportedHip = Pelvis + RightSupport.TransformPosition(Hip - Pelvis);
				const FQuat Rotation = FQuat::Slerp(RightSupport.GetRotation(), FQuat::Identity, Stand).GetNormalized();
				// The right hip is the rotation pivot; its planted leg extends as the torso rises.
				const FVector HipPath = FMath::Lerp(SupportedHip, Hip, Stand);
				Result = FTransform(Rotation, HipPath - Pelvis - Rotation.RotateVector(Hip - Pelvis));
			}
			return Result;
		}
		if (Pose.Z <= -2.0 && Pose.Z >= -3.0)
		{
			const double T = FMath::Clamp(-Pose.Z - 2.0, 0.0, 1.0);
			const FTransform Loaded = GetBulldozerPreparationBody(1.0);
			const FTransform& Impact = TouchdownBody();
			// Finish setting the shoulders during the lift. From closure to contact only translation changes.
			Result.Blend(Loaded, Impact, FMath::SmoothStep(0.045, 0.50, T));
			// One ballistic arc preserves the peak/landing height with constant downward acceleration.
			// Match the planted push's exit speed to the launch so release has no velocity discontinuity.
			constexpr double ReleaseHeight = 12.0;
			constexpr double Rise = 75.0 - ReleaseHeight;
			const double Launch = 2.0 * (Rise + FMath::Sqrt(Rise * (75.0 - Impact.GetLocation().Z)));
			const double Fall = Launch + ReleaseHeight - Impact.GetLocation().Z;
			double Height;
			if (T <= 1.0 / 3.0)
			{
				const double PushPower = 0.5 * Launch / (ReleaseHeight - Loaded.GetLocation().Z);
				Height = FMath::Lerp(Loaded.GetLocation().Z, ReleaseHeight, FMath::Pow(T * 3.0, PushPower));
			}
			else
			{
				const double Air = (T - 1.0 / 3.0) * 1.5;
				Height = ReleaseHeight + Launch * Air - Fall * Air * Air;
			}
			FVector Location = Result.GetLocation();
			Location.Z = Height;
			Result.SetLocation(Location);
		}
		else Result.Blend(FTransform::Identity, TouchdownBody(), FMath::Clamp(Pose.X, 0.0, 1.0));
		if (Pose.Z <= -4.0)
		{
			const double T = FMath::Clamp(-Pose.Z - 4.0, 0.0, 1.0);
			// The grounded bar catches first; the chassis compresses and rebounds once.
			const double Height = T < 0.20 ? -8.0 * (1.0 - FMath::Square(1.0 - T / 0.20))
				: T < 0.55 ? FMath::Lerp(-8.0, 10.0, RecoveryEase((T - 0.20) / 0.35))
				: 10.0 * (1.0 - RecoveryEase((T - 0.55) / 0.45));
			const FVector Left = GetBulldozerToeTip(0);
			const FVector Axis = (GetBulldozerToeTip(1) - Left).GetSafeNormal();
			const FVector Pivot = Left - FVector(0, -78.300017, 326.685997);
			const FVector Arm = Result.GetLocation() - Pivot;
			const FQuat Rock(Axis, Height / FVector::CrossProduct(Axis, Arm).Z);
			Result.SetLocation(Pivot + Rock.RotateVector(Arm));
			Result.SetRotation((Rock * Result.GetRotation()).GetNormalized());
			// The toe plates stop on contact. Let the elbows yield under a vertical stroke before the shoulder rebounds.
			const double Crush = FMath::SmoothStep(0.0, 0.19, T) * (1.0 - FMath::SmoothStep(0.19, 0.47, T));
			Result.AddToTranslation(FVector(0, 0, -9.0 * Crush));
		}
		else if (Pose.Z >= 0.0 && Pose.X >= 1.0)
		{
			Result.Blend(TouchdownBody(), SlideBody(), GetBulldozerSlideWeight(Pose.Z));
			// Each shoe catches on a different ridge. Drive the catches by distance so the
			// last one releases slowly as friction brings the machine to rest.
			const double Travel = GetBulldozerDashDistanceAlpha(Pose.Z);
			auto Catch = [](double Distance, double Start, double Peak, double End)
			{
				return FMath::SmoothStep(Start, Peak, Distance) * (1.0 - FMath::SmoothStep(Peak, End, Distance));
			};
			auto LeftRidges = [&](double D) { return Catch(D, 0.05, 0.16, 0.34) + 0.72 * Catch(D, 0.57, 0.67, 0.79); };
			auto RightRidges = [&](double D) { return 0.88 * Catch(D, 0.31, 0.42, 0.58) + 0.54 * Catch(D, 0.80, 0.87, 0.96); };
			const double LeftCatch = LeftRidges(Travel), RightCatch = RightRidges(Travel);
			const FVector Left = GetBulldozerPoseContact(0, Result);
			const FVector Right = GetBulldozerPoseContact(1, Result);
			const FVector Pelvis(0, -78.300017, 326.685997);
			const FVector Pivot = FMath::Lerp(Left, Right, 0.5 + 0.5 * (RightCatch - LeftCatch)) - Pelvis;
			const double Push = FMath::Square(FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(Pose.Z / 0.55, 0.0, 1.0)));
			const FQuat Shudder = FQuat(FVector::UpVector, FMath::DegreesToRadians(2.0 * (LeftCatch - RightCatch)))
				* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-4.0 * Push));
			Result.SetLocation(Pivot + Shudder.RotateVector(Result.GetLocation() - Pivot));
			Result.SetRotation((Shudder * Result.GetRotation()).GetNormalized());
			// The scraping bar climbs the ridge first. A smaller jolt travels back through the frame.
			const double RearLift = 3.5 * (LeftRidges(Travel - 0.04) + RightRidges(Travel - 0.04));
			const double FrontLift = 12.0 * (LeftCatch + RightCatch);
			const FVector RearPivot = GetToeTipRest(2) - Pelvis;
			const FQuat Heave(FVector::XAxisVector, FMath::Atan2(FrontLift - RearLift, Pivot.Y - RearPivot.Y));
			Result.SetLocation(RearPivot + Heave.RotateVector(Result.GetLocation() - RearPivot) + FVector(0, 0, RearLift));
			Result.SetRotation((Heave * Result.GetRotation()).GetNormalized());
		}
		return Result;
	}

	FVector4d GetBulldozerJointAngles(const int32 Side)
	{
		const FVector4d Angles = Side == 0 ? FVector4d(-49.516429, 13.850222, 90.566391, -15.970698)
			: FVector4d(-33.977726, -4.152265, -104.551791, 9.877234);
		return Angles * (UE_DOUBLE_PI / 180.0);
	}

	FVector2D GetBulldozerFootAngles(const int32 Side)
	{
		return FVector2D(9.0, 25.0) * (Side == 0 ? 1.0 : -1.0) * (UE_DOUBLE_PI / 180.0);
	}

	FVector GetBulldozerPoseContact(const int32 Side, const FTransform& BodyPose)
	{
		const FVector Pelvis(0, -78.300017, 326.685997);
		const FTransform Reference = ReferenceBody();
		const FVector Local = Reference.InverseTransformPosition(GetBulldozerToeTip(Side) - Pelvis);
		return Pelvis + BodyPose.TransformPosition(Local);
	}
}

FRigUnit_MuleBulldozer_Execute()
{
	FootTargets = WalkingTargets;
	FrontBarWeight = FMath::Clamp(Pose.X, 0.0, 1.0);
	FrontLiftWeight = FMath::Clamp(Pose.Y, 0.0, 1.0);
	RecoveryProgress = Pose.Z <= -6.0 ? FMath::Clamp(-Pose.Z - 6.0, 0.0, 1.0) : -1.0;
	RearSlideWeight = RecoveryProgress >= 0.0 ? 1.0 - FMath::SmoothStep(0.0, 0.3, RecoveryProgress)
		: Pose.Z >= 0.0 && FrontBarWeight >= 1.0 ? Ter::MuleRig::GetBulldozerSlideWeight(Pose.Z) : 0.0;
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	const FRigElementKey PelvisKey(PelvisBone, ERigElementType::Bone);
	const double LiftWeight = FMath::Clamp(Pose.Y, 0.0, 1.0);
	const double ActiveWeight = FMath::Max(FrontBarWeight, LiftWeight);
	// The authored push/flight must not inherit the walking body's spring or its blend weight.
	const double BodyWeight = Pose.Z <= -2.0 ? 1.0 : ActiveWeight;
	if (BodyWeight <= 0.0 || !Hierarchy || Hierarchy->GetIndex(PelvisKey) == INDEX_NONE || FootTargets.Num() != 4) return;

	FTransform GoalDelta = FTransform::Identity;
	const FRigElementKey RootKey(RootControl, ERigElementType::Control);
	if (!RootControl.IsNone() && Hierarchy->GetIndex(RootKey) != INDEX_NONE)
	{
		GoalDelta = Hierarchy->GetGlobalTransform(RootKey, true).Inverse() * Hierarchy->GetGlobalTransform(RootKey, false);
		GoalDelta.SetScale3D(FVector::OneVector);
	}
	// Keep the completed bar locked to the chest through descent, rebound and ground drag.
	const FTransform ContactBody = Pose.Z <= -4.0 && Pose.Z > -6.0 ? Ter::MuleRig::TouchdownBody() : BodyPresentation;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FVector Contact = Index < 2 ? Ter::MuleRig::GetBulldozerPoseContact(Index, ContactBody) : Ter::MuleRig::GetToeTipRest(Index);
		if (Index >= 2 && RecoveryProgress < 0.0 && (Pose.Z <= -2.0 || FrontBarWeight >= 1.0))
		{
			// Leave the rear supports behind the advancing pelvis until they drive the slide.
			Contact.Y -= Pose.Z <= -2.0 ? Ter::MuleRig::GetBulldozerSlamTravel(-Pose.Z - 2.0) : Ter::MuleRig::BulldozerSlamTravel;
		}
		if (Index < 2 && Pose.Z < -4.0 && Pose.Z > -5.0)
		{
			// The plate catches first. The shoulder takes the blow and recoils once;
			// the short loaded interval precedes lift-off, and damping settles it before the dash.
			const double Time = -4.0 - Pose.Z;
			const double Recoil = FMath::SmoothStep(0.20, 0.48, Time) * (1.0 - FMath::SmoothStep(0.48, 0.94, Time));
			const FVector Pelvis(0, -78.300017, 326.685997);
			const FVector Pivot = Pelvis + BodyPresentation.TransformPosition(Ter::MuleRig::GetFrontShoulderPivotRest(Index) - Pelvis);
			const FVector Axle = BodyPresentation.TransformVectorNoScale(Ter::MuleRig::GetFrontShoulderAxisRest(Index));
			Contact = Pivot + FQuat(Axle, FMath::DegreesToRadians(6.5 * Recoil)).RotateVector(Contact - Pivot);
		}
		if (RecoveryProgress >= 0.0)
		{
			if (Index < 2)
			{
				const double Step = Ter::MuleRig::GetBulldozerRecoveryStep(Index, RecoveryProgress);
				const FTransform LowBody = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 1));
				// Swinging legs follow hinge animation; these are constraints only for the supporting legs.
				Contact = Step <= 0.0 ? Ter::MuleRig::GetBulldozerPoseContact(Index, LowBody) : Ter::MuleRig::GetBulldozerRecoveryContact(Index);
			}
			else
			{
				const FVector SlideTip = Index == 2 ? FVector(86.036, -651.394, 51.141) : FVector(-99.382, -645.492, 18.599);
				const double Step = Index == 2 ? RecoveryProgress / Ter::MuleRig::RightPlant
					: (RecoveryProgress - Ter::MuleRig::LeftRelease) / (0.90 - Ter::MuleRig::LeftRelease);
				const double Ground = Contact.Z;
				Contact = FMath::Lerp(SlideTip, Contact, Ter::MuleRig::RecoveryEase(Step));
				Contact.Z = FMath::Lerp(SlideTip.Z, Ground, FMath::SmoothStep(0.0, 0.09, RecoveryProgress));
			}
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Contact));
			continue;
		}
		const FTransform Target(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Contact));
		FootTargets[Index].Blend(WalkingTargets[Index], Target, Index < 2 ? FrontBarWeight : ActiveWeight);
		if (Index < 2) FootTargets[Index].AddToTranslation(GoalDelta.TransformVectorNoScale(FVector(0, -25, 55)) * FrontLiftWeight);
	}
	FTransform Body = Hierarchy->GetGlobalTransform(PelvisKey, true) * GoalDelta;
	Body.SetRotation((BodyPresentation.GetRotation() * Body.GetRotation()).GetNormalized());
	Body.AddToTranslation(BodyPresentation.GetTranslation());
	FTransform Blended;
	Blended.Blend(Hierarchy->GetGlobalTransform(PelvisKey, false), Body, BodyWeight);
	Hierarchy->SetGlobalTransform(PelvisKey, Blended, false, true);
}
