#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Rigs/RigHierarchy.h"

namespace Ter::MuleRig
{
	static const FVector ChassisPivot(0, -78.300017, 326.685997);

	// User-authored Blender slam (frame 1) and slide (frame 40) share these asymmetric
	// hinge coordinates. The chassis changes pose while the complete front assembly stays rigid.
	FVector4d GetBulldozerJointAngles(const int32 Side)
	{
		const FVector4d Degrees = Side == 0 ? FVector4d(-49.516429, 13.850222, 90.566391, -15.970698)
			: FVector4d(-33.977726, -4.152265, -104.551791, 9.877234);
		return Degrees * (UE_DOUBLE_PI / 180.0);
	}

	FVector4d GetBulldozerClosingHinges(int32 Side, const FVector4d& From, double Weight, double PosePhase, double& WristWeight)
	{
		const double Arch = 4.0 * Weight * (1.0 - Weight);
		const bool bRight = Side == 1;
		const double Fold = Weight + (bRight ? 0.22 : 0.25) * Arch;
		WristWeight = bRight ? Weight - 0.18 * Arch : Weight;
		const FVector4d To = GetBulldozerJointAngles(Side);
		FVector4d Angles(FMath::Lerp(From.X, To.X, bRight ? Weight + 0.105 * Arch : Fold),
			FMath::Lerp(From.Y, To.Y, bRight ? Fold : Weight),
			FMath::Lerp(From.Z, To.Z, bRight ? Weight + 0.10 * Arch : Weight), FMath::Lerp(From.W, To.W, Fold));
		if (bRight)
		{
			// Bring the elbow in on the steering bearing while the heavier shoe still trails.
			const double Lead = 1.0 - FMath::SmoothStep(0.0, 0.50, Weight);
			Angles.Y += FMath::DegreesToRadians(20.0 * Lead - 5.0) * Arch;
		}
		else
		{
			const double Underpass = 1.0 - FMath::SmoothStep(0.34, 0.70, Weight);
			Angles.X -= FMath::DegreesToRadians(4.0 + 18.0 * Underpass) * Arch;
			Angles.Z -= FMath::DegreesToRadians(9.0) * Arch;
		}
		if (PosePhase >= -3.0 && PosePhase <= -2.0)
		{
			// The X is already readable halfway down. Unwind both shoulders through contact
			// on the fall clock, with distinct housing angles to clear the overlapping armor.
			const double Fall = FMath::Clamp((-2.0 - PosePhase - BulldozerCrest) / (1.0 - BulldozerCrest), 0.0, 1.0);
			const double Load = FMath::SmoothStep(0.28, 1.0, Weight) * (1.0 - FMath::Square(Fall));
			const FVector4d RaisedDegrees = bRight ? FVector4d(18, -5, -14, -4) : FVector4d(15, 5, 10, 0);
			Angles += RaisedDegrees * (Load * UE_DOUBLE_PI / 180.0);
		}
		return Angles;
	}

	static const FTransform& TouchdownBody()
	{
		static const FTransform Body(FQuat(-0.246355355, -0.008147055, 0.010439090, 0.969089210).GetNormalized(),
			FVector(-1.250991, 1.566566, -43.823839));
		return Body;
	}

	static FVector OnChassis(const FVector& Local, const FTransform& Body)
	{
		return ChassisPivot + Body.TransformPosition(Local);
	}

	FVector GetBulldozerToeContact(int32 Side, const FTransform& Body)
	{
		// Original joint targets in chassis space, from the authored reference frame.
		static const FTransform Reference(TouchdownBody().GetRotation(), FVector(-1.250991, 1.566566, -41.548645));
		static const FVector Local[] = {Reference.InverseTransformPosition(GetBulldozerToeTip(0) - ChassisPivot),
			Reference.InverseTransformPosition(GetBulldozerToeTip(1) - ChassisPivot)};
		return OnChassis(Local[Side], Body);
	}

	FVector GetBulldozerGroundContact(const FTransform& Body)
	{
		// Actual LOD0 hull of the supporting left wrist, in Body_008 pivot space.
		// The load rolls from Lower05 onto Lower08 and back as the torso settles into its slide.
		static const FVector Edges[] = {
			{-103.944463, 350.296588, -132.854935}, {-70.568326, 307.944155, -142.487775},
			{-73.335716, 305.605863, -142.611939}, {-22.893962, 334.886818, -138.963400}};
		const FVector Up = Body.GetRotation().UnrotateVector(FVector::UpVector);
		int32 Lowest = 0;
		for (int32 I = 1; I < UE_ARRAY_COUNT(Edges); ++I)
			if (FVector::DotProduct(Up, Edges[I] - Edges[Lowest]) < 0) Lowest = I;
		return OnChassis(Edges[Lowest], Body);
	}

	FVector GetBulldozerRaisedPlate(const FTransform& Body)
	{
		return OnChassis(FVector(92.689804, 284.837913, -57.538943), Body);
	}

	// Lean over the planted toes during preparation. Give this horizontal offset back
	// during the drive so the arms open from the start of the shared HeavyPlant lift.
	static double GetDriveLean()
	{
		static const double Lean = [] {
			const FVector Shoulder = GetFrontShoulderPivotRest(0) - ChassisPivot;
			return HeavyPlant::BodyPose(HeavyPlant::FrontPushEnd).TransformPosition(Shoulder).Y
				- HeavyPlant::BodyPose(HeavyPlant::Loaded).TransformPosition(Shoulder).Y;
		}();
		return Lean;
	}

	double GetBulldozerCrest()
	{
		return BulldozerCrest;
	}

	static double RiseProgressFromCrest(double SecondsBeforeCrest, double RiseSeconds)
	{
		const double FromCrest = FMath::Clamp(SecondsBeforeCrest / RiseSeconds, 0.0, 1.0);
		const double Drop = FMath::Square(FromCrest) * (1.0 + 2.0 * FromCrest * (1.0 - FromCrest));
		const double Source = HeavyPlant::RiseTimeAtHeight(1.0 - Drop);
		return BulldozerCrest * (Source - HeavyPlant::Loaded) / (HeavyPlant::Apex - HeavyPlant::Loaded);
	}

	double GetBulldozerPlaybackProgress(double Seconds, double RiseSeconds, double FallSeconds)
	{
		if (Seconds < RiseSeconds) return RiseProgressFromCrest(RiseSeconds - Seconds, RiseSeconds);
		// BodyPose already squares the descent. Carry that speed all the way to contact.
		return FMath::Lerp(BulldozerCrest, 1.0, FMath::Clamp((Seconds - RiseSeconds) / FallSeconds, 0.0, 1.0));
	}

	static double RecoveryEase(const double T)
	{
		const double A = FMath::Clamp(T, 0.0, 1.0);
		return A * A * A * (A * (A * 6.0 - 15.0) + 10.0);
	}

	static const FTransform& SlideBody()
	{
		// Frame 40 with a slight chassis tilt to carry the load on the original folded wrist.
		static const FTransform Pose(FQuat(-0.03287864, -0.02089248, 0.01147506, 0.99917507).GetNormalized(),
			FVector(-1.250991, 1.566536, -163.549689));
		return Pose;
	}

	double GetBulldozerSlideWeight(const double Progress)
	{
		return FMath::SmoothStep(BulldozerDriveEnd, 0.60, Progress);
	}

	double GetBulldozerDashDistanceAlpha(const double Progress)
	{
		// Integrate a squared speed ramp and squared drag. The loaded part covers 182 cm
		// at defaults, within the hind-leg stroke of the asymmetric authored posture.
		const double T = FMath::Clamp(Progress, 0.0, 1.0);
		if (T <= BulldozerDriveEnd)
			return T * FMath::Square(T / BulldozerDriveEnd);
		const double Remaining = (1.0 - T) / (1.0 - BulldozerDriveEnd);
		return 1.0 - (1.0 - T) * FMath::Square(Remaining);
	}

	FVector4d GetBulldozerSlideRearAngles(const int32 RearIndex)
	{
		return (RearIndex == 0 ? FVector4d(52.867022, -2.965381, 19.710702, 82.447442)
			: FVector4d(-47.483991, -1.019792, -20.039066, -80.107890)) * (UE_DOUBLE_PI / 180.0);
	}

	FVector GetBulldozerReboundPose(const double Progress, const double FrontReleaseProgress, const double RiseSeconds)
	{
		const double T = FMath::Clamp(Progress, 0.0, 1.0);
		// Foot release only changes the arm timeline; Z keeps the original body clock unchanged.
		const double Release = FMath::Clamp(FrontReleaseProgress, BulldozerToeOff, 1.0);
		// Only the start of the cross leads the crest by six 60 Hz playback frames.
		const double CloseStart = FMath::Max(Release, RiseProgressFromCrest(6.0 / 60.0, RiseSeconds));
		const double CloseEnd = (BulldozerCrest + 1.0) * 0.5;
		const double Closure = FMath::SmoothStep(CloseStart, FMath::Max(CloseStart + 0.01, CloseEnd), T);
		// Keep the full toe-off-to-crest clock for the elbow and trailing wrist.
		const double Lift = FMath::Clamp((T - Release) / FMath::Max(BulldozerCrest - Release, 0.085), 0.0, 1.0);
		return FVector(Closure, Lift * (1.0 - Closure), -2.0 - T);
	}

	// The strike rocks about the planted wrist on its own clock, ahead of the horizontal pull.
	static constexpr double ImpactRockSeconds = 0.55 / 1.3;

	FVector GetBulldozerImpactPose(const double Seconds, const double HoldSeconds)
	{
		const double Start = FMath::Max(HoldSeconds * 0.5, HoldSeconds - BulldozerPullbackSeconds);
		const double Pull = FMath::SmoothStep(Start, HoldSeconds, Seconds);
		const double Rebound = FMath::Min(0.22, Start * 0.8);
		const double Rock = Seconds <= Rebound ? Seconds / ImpactRockSeconds : FMath::Lerp(Rebound / ImpactRockSeconds, 1.0,
			Start > Rebound ? FMath::Clamp((Seconds - Rebound) / (Start - Rebound), 0.0, 1.0) : 1.0);
		return FVector(1, -Pull, -4.0 - Rock);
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
		const double Load = FMath::SmoothStep(0.0, 1.0, Alpha);
		FTransform Body = HeavyPlant::BodyPose(HeavyPlant::Loaded * FMath::Clamp(Alpha, 0.0, 1.0));
		Body.AddToTranslation(FVector(0, GetDriveLean() * Load, 0));
		return Body;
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
			double Drop = 0.0;
			if (T <= BulldozerCrest)
			{
				const double Time = FMath::Lerp(HeavyPlant::Loaded, HeavyPlant::Apex, T / BulldozerCrest);
				Result = HeavyPlant::BodyPose(Time);
				Result.AddToTranslation(FVector(0, GetDriveLean() * (1.0 - FMath::SmoothStep(HeavyPlant::Loaded, HeavyPlant::FrontPushEnd, Time)), 0));
				// Transfer the load back over the hind feet while the front treads still grip.
				// Leave extension in the elbows for the last push and ease back onto the crest arc.
				const double Setback = FMath::SmoothStep(0.19, BulldozerToeOff, T) * (1.0 - FMath::SmoothStep(BulldozerToeOff, 0.53, T));
				Result.AddToTranslation(FVector(0, -14.0, -17.0) * Setback);
			}
			else
			{
				static const FTransform Crest = HeavyPlant::BodyPose(HeavyPlant::Apex);
				Drop = FMath::Square((T - BulldozerCrest) / (1.0 - BulldozerCrest));
				Result.Blend(Crest, TouchdownBody(), Drop);
			}
			// The reference rises over stationary rear soles. Reintroduce capsule
			// travel during descent so the folded wrist arrives at its gameplay contact.
			Result.AddToTranslation(FVector(0, -GetBulldozerSlamTravel(T) * (1.0 - Drop), 0));
		}
		else Result.Blend(FTransform::Identity, TouchdownBody(), FMath::Clamp(Pose.X, 0.0, 1.0));
		constexpr double RearLoadDegrees = 1.25;
		double WristRockDegrees = 0.0;
		if (Pose.Z <= -4.0)
		{
			const double Seconds = FMath::Clamp(-Pose.Z - 4.0, 0.0, 1.0) * ImpactRockSeconds;
			// Bottom out over the wrist, rebound past the contact pose, then settle into the drive.
			if (Seconds < 0.09)
				WristRockDegrees = 8.0 * (1.0 - FMath::Square(1.0 - Seconds / 0.09));
			else if (Seconds < 0.22)
				WristRockDegrees = FMath::Lerp(8.0, -2.25, FMath::SmoothStep(0.09, 0.22, Seconds));
			else if (Seconds < 0.32)
				WristRockDegrees = FMath::Lerp(-2.25, 2.1, FMath::SmoothStep(0.22, 0.32, Seconds));
			else
				WristRockDegrees = FMath::Lerp(2.1, RearLoadDegrees, FMath::SmoothStep(0.32, ImpactRockSeconds, Seconds));
		}
		else if (Pose.Z >= 0.0 && Pose.X >= 1.0)
		{
			const double Glide = GetBulldozerSlideWeight(Pose.Z);
			Result.Blend(TouchdownBody(), SlideBody(), Glide);
			WristRockDegrees = RearLoadDegrees * (1.0 - FMath::SmoothStep(0.0, BulldozerDriveEnd, Pose.Z));

			// Each shoe catches on a different ridge. Drive the catches by distance so the
			// last one releases slowly as friction brings the machine to rest.
			const double Travel = GetBulldozerDashDistanceAlpha(Pose.Z);
			auto Catch = [](double Distance, double Start, double Peak, double End)
			{
				return FMath::SmoothStep(Start, Peak, Distance) * (1.0 - FMath::SmoothStep(Peak, End, Distance));
			};
			auto LeftRidges = [&](double D) { return Catch(D, 0.05, 0.16, 0.34) + 0.72 * Catch(D, 0.57, 0.67, 0.79); };
			auto RightRidges = [&](double D) { return 0.88 * Catch(D, 0.31, 0.42, 0.58) + 0.54 * Catch(D, 0.80, 0.87, 0.96); };
			const double LeftCatch = Glide * LeftRidges(Travel), RightCatch = Glide * RightRidges(Travel);
			const FVector Pivot = GetBulldozerGroundContact(Result) - ChassisPivot;
			const FQuat Shudder(FVector::UpVector, FMath::DegreesToRadians(4.0 * (LeftCatch - RightCatch)));
			Result.SetLocation(Pivot + Shudder.RotateVector(Result.GetLocation() - Pivot));
			Result.SetRotation((Shudder * Result.GetRotation()).GetNormalized());
		}
		if (WristRockDegrees != 0.0)
		{
			// The wrist bears the chassis as the hind suspension compresses and drives back out.
			const FVector Pivot = GetBulldozerGroundContact(Result) - ChassisPivot;
			const FQuat Rock(FVector::XAxisVector, FMath::DegreesToRadians(WristRockDegrees));
			Result.SetLocation(Pivot + Rock.RotateVector(Result.GetLocation() - Pivot));
			Result.SetRotation((Rock * Result.GetRotation()).GetNormalized());
		}
		if (Pose.Z <= -4.0 || (Pose.Z >= 0.0 && Pose.X >= 1.0))
			Result.AddToTranslation(FVector(0, 0, BulldozerFloorZ - GetBulldozerGroundContact(Result).Z));
		return Result;
	}

	FVector2D GetBulldozerFootAngles(const int32 Side)
	{
		return FVector2D(9.0, 25.0) * (Side == 0 ? 1.0 : -1.0) * (UE_DOUBLE_PI / 180.0);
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
	const bool bDriving = Pose.Z >= 0.0 && Pose.Z <= Ter::MuleRig::BulldozerDriveEnd && FrontBarWeight >= 1.0;
	const double Pullback = bDriving ? 1.0 - FMath::SmoothStep(0.0, Ter::MuleRig::BulldozerDriveEnd, Pose.Z)
		: (Pose.Z >= -5.0 && Pose.Z <= -4.0 ? FMath::Clamp(-Pose.Y, 0.0, 1.0) : 0.0);
	if (Pullback > 0.0) FrontLiftWeight = -Pullback;
	const bool bFourFeet = Pose.Z == Ter::MuleRig::BulldozerWindupPose || (Pose.Z <= -2.0 && Pose.Z >= -3.0 && Pose.X + Pose.Y == 0.0);
	const bool bRearSupport = bFourFeet || (Pose.Z <= -2.0 && Pose.Z > -6.0) || bDriving;
	if (bRearSupport) RearSlideWeight = bFourFeet ? Ter::MuleRig::BulldozerFourFootPlant : (bDriving || Pose.Z == -5.0 ? -2.0 : -1.0);
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	const FRigElementKey PelvisKey(PelvisBone, ERigElementType::Bone);
	const double LiftWeight = FMath::Clamp(Pose.Y, 0.0, 1.0);
	const double ActiveWeight = FMath::Max(FrontBarWeight, LiftWeight);
	// The rear-supported lift must not inherit the walking body's spring or its blend weight.
	const double BodyWeight = Pose.Z <= -2.0 ? 1.0 : ActiveWeight;
	if (!Hierarchy || FootTargets.Num() != 4) return;
	bRearLandedThisFrame = false;
	if (!bRearSupport)
	{
		PlantWorld.Reset();
		RearStepper = INDEX_NONE;
	}
	if (BodyWeight <= 0.0 && ExitTime < 0.0) return;
	const int32 PelvisIndex = Hierarchy->GetIndex(PelvisKey);
	if (PelvisIndex == INDEX_NONE) return;
	if (BodyWeight <= 0.0)
	{
		// Gameplay has already cancelled the strike. Unfold from the rendered pose into the incoming gait or flinch.
		const double Weight = 1.0 - FMath::SmoothStep(0.0, 0.25, ExitTime);
		FTransform Body;
		Body.Blend(Hierarchy->GetGlobalTransformByIndex(PelvisIndex, false), ExitBody, Weight);
		Hierarchy->SetGlobalTransformByIndex(PelvisIndex, Body, false, true);
		for (int32 Index = 0; Index < 4; ++Index)
			FootTargets[Index].Blend(WalkingTargets[Index], ExitFeet[Index], Weight);
		FrontBarWeight = ExitWeights.X * Weight;
		FrontLiftWeight = ExitWeights.Y * Weight;
		RearSlideWeight = ExitWeights.Z * Weight;
		ExitTime = Weight > 0.0 ? ExitTime + ExecuteContext.GetDeltaTime() : -1.0;
		return;
	}

	FTransform GoalDelta = FTransform::Identity;
	const FRigElementKey RootKey(RootControl, ERigElementType::Control);
	if (!RootControl.IsNone() && Hierarchy->GetIndex(RootKey) != INDEX_NONE)
	{
		GoalDelta = Hierarchy->GetGlobalTransform(RootKey, true).Inverse() * Hierarchy->GetGlobalTransform(RootKey, false);
		GoalDelta.SetScale3D(FVector::OneVector);
	}
	const FTransform& ToWorld = ExecuteContext.GetToWorldSpaceTransform();
	if (bRearSupport && PlantWorld.IsEmpty())
	{
		for (const FTransform& Foot : WalkingTargets)
			PlantWorld.Add(ToWorld.TransformPosition(Foot.GetLocation()));
		PlantAnchor = PlantWorld;
		PlantToWorld = ToWorld;
		RearStepper = INDEX_NONE;
	}
	FVector RearSwing = FVector::ZeroVector;
	if (bRearSupport)
	{
		// The carrier turns a homing bulldozer about its planted hind feet: their rest midpoint in the captured frame,
		// which its slam travel leaves behind. Each rear foot's stance under the turned body swings about that point.
		using namespace Ter::MuleRig;
		const FQuat Turn = ToWorld.GetRotation() * PlantToWorld.GetRotation().Inverse();
		const FVector Pivot = PlantToWorld.TransformPosition((GetToeTipRest(2) + GetToeTipRest(3)) * 0.5);
		auto Home = [&](int32 Index) { return Pivot + Turn.RotateVector(PlantAnchor[Index] - Pivot); };
		// Lift through impact (Z -2..-3) covers the whole turn; a step still in the air at impact finishes in the hold.
		if (RearStepper == INDEX_NONE && Pose.Z >= -3.0 && Pose.Z <= -2.0)
		{
			double Drift = HindStepTrigger;
			for (int32 Index = 2; Index < 4; ++Index)
			{
				const double FootDrift = FVector::Dist2D(PlantWorld[Index], Home(Index));
				if (FootDrift > Drift)
				{
					Drift = FootDrift;
					RearStepper = Index;
				}
			}
			if (RearStepper != INDEX_NONE)
			{
				RearStepTime = 0.0;
				RearSwingStart = PlantWorld[RearStepper];
			}
		}
		if (RearStepper != INDEX_NONE)
		{
			// Land past the stance in the direction the body turned, a long stride rather than a shuffle.
			FVector Land = Home(RearStepper);
			Land += (Land - RearSwingStart).GetSafeNormal2D() * HindStepLead;
			RearStepTime += ExecuteContext.GetDeltaTime();
			const double Alpha = FMath::Min(RearStepTime / HindStepDuration, 1.0);
			if (Alpha >= 1.0)
			{
				PlantWorld[RearStepper] = Land;
				RearStepper = INDEX_NONE;
				bRearLandedThisFrame = true;
			}
			else
			{
				RearSwing = FMath::Lerp(RearSwingStart, Land, FMath::SmoothStep(0.0, 1.0, Alpha))
					+ FVector::UpVector * (HindStepHeight * 4.0 * Alpha * (1.0 - Alpha));
			}
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (bRearSupport && (Index >= 2 || (Pose.Z >= -3.0 && Pose.Z <= -2.0 && FrontBarWeight == 0.0)))
		{
			FootTargets[Index].SetLocation(ToWorld.InverseTransformPosition(Index == RearStepper ? RearSwing : PlantWorld[Index]));
			continue;
		}
		FVector Contact = Ter::MuleRig::GetToeTipRest(Index);
		if (Index < 2)
		{
			Contact = Ter::MuleRig::GetBulldozerToeContact(Index, BodyPresentation);
		}
		if (Index >= 2 && RecoveryProgress < 0.0 && FrontBarWeight >= 1.0)
		{
			// Leave the rear supports behind the advancing pelvis until they drive the slide.
			Contact.Y -= Ter::MuleRig::BulldozerSlamTravel;
		}
		if (RecoveryProgress >= 0.0)
		{
			if (Index < 2)
			{
				const double Step = Ter::MuleRig::GetBulldozerRecoveryStep(Index, RecoveryProgress);
				const FTransform LowBody = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 1));
				// Swinging legs follow hinge animation; these are constraints only for the supporting legs.
				Contact = Step <= 0.0 ? Ter::MuleRig::GetBulldozerToeContact(Index, LowBody) : Ter::MuleRig::GetBulldozerRecoveryContact(Index);
			}
			else
			{
				const FVector SlideTip = Index == 2 ? FVector(104.143446, -638.490724, 8.571792) : FVector(-108.977557, -640.604716, 9.050831);
				const double Step = Index == 2 ? RecoveryProgress / Ter::MuleRig::RightPlant
					: (RecoveryProgress - Ter::MuleRig::LeftRelease) / (0.90 - Ter::MuleRig::LeftRelease);
				const double Ground = Contact.Z;
				Contact = FMath::Lerp(SlideTip, Contact, Ter::MuleRig::RecoveryEase(Step));
				const double Swing = FMath::Clamp(Step, 0.0, 1.0);
				Contact.Z = FMath::Lerp(SlideTip.Z, Ground, Ter::MuleRig::RecoveryEase(Swing))
					+ 52.0 * FMath::Square(FMath::Sin(UE_DOUBLE_PI * Swing));
			}
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Contact));
			continue;
		}
		const FTransform Target(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Contact));
		FootTargets[Index].Blend(WalkingTargets[Index], Target, Index < 2 ? FrontBarWeight : ActiveWeight);
	}
	FTransform Body = Hierarchy->GetGlobalTransform(PelvisKey, true) * GoalDelta;
	Body.SetRotation((BodyPresentation.GetRotation() * Body.GetRotation()).GetNormalized());
	Body.AddToTranslation(BodyPresentation.GetTranslation());
	if (Pullback > 0.0)
	{
		// Keep the attack contacts in their original space. Only the sprung chassis moves
		// backwards along the support plane, then returns during the first driving stroke.
		const FVector Forward = BodyPresentation.GetRotation().RotateVector(
			Ter::MuleRig::GetBulldozerBodyPose(Pose).GetRotation().UnrotateVector(FVector::YAxisVector));
		Body.AddToTranslation(-Forward * (Ter::MuleRig::BulldozerPullbackDistance * Pullback));
	}
	FTransform Blended;
	Blended.Blend(Hierarchy->GetGlobalTransform(PelvisKey, false), Body, BodyWeight);
	Hierarchy->SetGlobalTransform(PelvisKey, Blended, false, true);
	if (RecoveryProgress < 0.0)
	{
		ExitTime = 0.0;
		ExitBody = Blended;
		ExitFeet = FootTargets;
		ExitWeights = FVector(FrontBarWeight, FrontLiftWeight, RearSlideWeight);
	}
	else ExitTime = -1.0;
}
