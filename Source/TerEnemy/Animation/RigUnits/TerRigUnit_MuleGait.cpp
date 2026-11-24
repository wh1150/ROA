// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleGait.h"

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Rigs/RigHierarchy.h"

namespace Ter::MuleGaitPrivate
{
	constexpr int32 MuleFootCount = 4;

	// FL, FR, BL, BR phase offsets for the sequential FL -> BR -> FR -> BL order.
	constexpr double FootPhaseOffsets[MuleFootCount] = {0.0, 0.5, 0.75, 0.25};
	constexpr bool bFootIsFront[MuleFootCount] = {true, true, false, false};
	constexpr bool bFootIsLeft[MuleFootCount] = {true, false, true, false};

	// Swing segments: lift [0, 0.2), arc [0.2, 0.75), slam [0.75, 1].
	constexpr double LiftEnd = 0.2;
	constexpr double SlamStart = 0.75;
	constexpr double LiftHeight = 0.7;
	constexpr double MinMoveSpeed = 5.0;
	constexpr double VelocitySmoothingHalfLife = 0.1;
	constexpr double StanceFoldRelaxTime = 0.4;
	constexpr double TeleportDistance = 1000.0;
	constexpr double TurnRampTime = 0.5;

	static double EaseOut(const double X)
	{
		return 1.0 - FMath::Square(1.0 - X);
	}

	static double SwingHorizontal(const double S)
	{
		if (S < LiftEnd)
		{
			return 0.05 * FMath::Square(S / LiftEnd);
		}
		if (S < SlamStart)
		{
			return 0.05 + 0.8 * FMath::SmoothStep(0.0, 1.0, (S - LiftEnd) / (SlamStart - LiftEnd));
		}
		return 0.85 + 0.15 * (S - SlamStart) / (1.0 - SlamStart);
	}

	static double SwingVertical(const double S)
	{
		if (S < LiftEnd)
		{
			return LiftHeight * EaseOut(S / LiftEnd);
		}
		if (S < SlamStart)
		{
			return LiftHeight + (1.0 - LiftHeight) * FMath::Sin(UE_DOUBLE_PI * (S - LiftEnd) / (SlamStart - LiftEnd));
		}
		// Ease-in: slow start, accelerating into the ground.
		return LiftHeight * (1.0 - FMath::Square((S - SlamStart) / (1.0 - SlamStart)));
	}

	static double SwingFold(const double S, const double Extend, const double LandFold)
	{
		if (S < LiftEnd)
		{
			return -Extend * EaseOut(S / LiftEnd);
		}
		if (S < SlamStart)
		{
			return -Extend;
		}
		return FMath::Lerp(-Extend, LandFold, FMath::Square((S - SlamStart) / (1.0 - SlamStart)));
	}

	static double LandingCompression(const double Time, const double CompressTime, const double RecoverTime)
	{
		if (Time < CompressTime)
		{
			return EaseOut(Time / CompressTime);
		}
		return 1.0 - FMath::SmoothStep(0.0, 1.0, (Time - CompressTime) / RecoverTime);
	}

	// Peak displacement of x'' = -w^2 x - 2 z w x' released from rest with unit velocity.
	static double SpringPeakPerUnitVelocity(const double Omega, const double Zeta)
	{
		const double Z = FMath::Clamp(Zeta, 0.05, 0.99);
		const double OmegaD = Omega * FMath::Sqrt(1.0 - Z * Z);
		const double PeakTime = FMath::Atan2(OmegaD, Z * Omega) / OmegaD;
		return FMath::Exp(-Z * Omega * PeakTime) * FMath::Sin(OmegaD * PeakTime) / OmegaD;
	}

	static void StepSpring(
		double& Value,
		double& Velocity,
		const double Target,
		const double Omega,
		const double Zeta,
		const double DeltaTime)
	{
		const int32 SubSteps = FMath::Max(1, FMath::CeilToInt(DeltaTime * 240.0));
		const double Step = DeltaTime / SubSteps;
		for (int32 Index = 0; Index < SubSteps; ++Index)
		{
			Velocity += (Omega * Omega * (Target - Value) - 2.0 * Zeta * Omega * Velocity) * Step;
			Value += Velocity * Step;
		}
	}

	static double HalfLifeAlpha(const double DeltaTime, const double HalfLife)
	{
		return HalfLife > UE_DOUBLE_SMALL_NUMBER ? 1.0 - FMath::Exp2(-DeltaTime / HalfLife) : 1.0;
	}

	static FVector Planar(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}
}

FRigUnit_MuleGait::FRigUnit_MuleGait()
	: RootControl(NAME_None)
	, PelvisBone(TEXT("Body_008"))
	, StrideLength(220.0)
	, StepHeightMin(80.0)
	, StepHeightMax(120.0)
	, CycleTimeMin(1.6)
	, CycleTimeMax(2.0)
	, DutyFactor(0.75)
	, MaxBodySpeed(130.0)
	, BodyAcceleration(120.0)
	, MaxTurnRate(25.0)
	, bFaceMoveDirection(false)
	, BodyFollowHalfLife(0.1)
	, LandingDipDepth(5.0)
	, LandingPitchAngle(1.5)
	, SwingRollAngle(2.0)
	, BodySpringFrequency(2.5)
	, BodySpringDamping(0.45)
	, FootExtend(1.0)
	, LandingFold(0.6)
	, LandingCompressTime(0.1)
	, LandingRecoverTime(0.2)
	, IdleStepTolerance(25.0)
	, MaxFootOffset(110.0)
	, bReset(false)
	, Speed(0.0)
	, Phase(0.0)
	, bLandedThisFrame(false)
	, LandedFootIndex(INDEX_NONE)
	, LandedFootLocation(FVector::ZeroVector)
	, LandingCounter(0)
	, bValid(false)
	, BodyWorld(FTransform::Identity)
	, BodyVelocity(FVector::ZeroVector)
	, BodyYawRate(0.0)
	, DipOffset(0.0)
	, DipVelocity(0.0)
	, PitchAngle(0.0)
	, PitchVelocity(0.0)
	, RollAngle(0.0)
	, RollVelocity(0.0)
	, bInitialized(false)
	, bWasStepping(false)
	, GaitPhase(0.0)
	, LastLandedFoot(INDEX_NONE)
	, LastLandingWorld(FVector::ZeroVector)
	, LandingEvents(0)
{
	using namespace Ter::MuleGaitPrivate;

	FootTargets.SetNum(MuleFootCount);
	FootFolds.Init(0.0, MuleFootCount);
	AnkleCompressions.Init(0.0, MuleFootCount);
	Feet.SetNum(MuleFootCount);
}

FRigUnit_MuleGait_Execute()
{
	using namespace Ter::MuleGaitPrivate;

	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	bLandedThisFrame = false;
	FootTargets.SetNum(MuleFootCount);
	FootFolds.SetNum(MuleFootCount);
	AnkleCompressions.SetNum(MuleFootCount);
	if (Feet.Num() != MuleFootCount)
	{
		Feet.SetNum(MuleFootCount);
		bInitialized = false;
	}

	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	const FRigElementKey PelvisKey(PelvisBone, ERigElementType::Bone);
	bValid = Hierarchy != nullptr && Hierarchy->GetIndex(PelvisKey) != INDEX_NONE;
	if (!bValid)
	{
		return;
	}

	const double DeltaTime = FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, 0.1);
	const FTransform& ToWorld = ExecuteContext.GetToWorldSpaceTransform();

	// Goal = RootControl's offset from its initial transform, or the component itself.
	FTransform GoalDelta = FTransform::Identity;
	const FRigElementKey RootKey(RootControl, ERigElementType::Control);
	if (!RootControl.IsNone() && Hierarchy->GetIndex(RootKey) != INDEX_NONE)
	{
		GoalDelta = Hierarchy->GetGlobalTransform(RootKey, true).Inverse() * Hierarchy->GetGlobalTransform(RootKey, false);
		GoalDelta.SetScale3D(FVector::OneVector);
	}
	const FTransform GoalWorld = GoalDelta * ToWorld;

	static const FName UpperBones[] = {TEXT("Leg_FL_Upper"), TEXT("Leg_FR_Upper"),
		TEXT("Leg_BL_Upper"), TEXT("Leg_BR_Upper")};
	FVector RestTips[MuleFootCount];
	for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
	{
		RestTips[FootIndex] = Ter::MuleRig::GetToeTipRest(FootIndex);
		if ((BrokenLegMask & (1 << FootIndex)) != 0)
		{
			const double GroundZ = RestTips[FootIndex].Z;
			const FVector Hip = Hierarchy->GetGlobalTransform(FRigElementKey(UpperBones[FootIndex], ERigElementType::Bone), true).GetLocation();
			RestTips[FootIndex] = FMath::Lerp(Hip, Ter::MuleRig::GetStumpContactRest(FootIndex), 0.5);
			RestTips[FootIndex].Z = GroundZ;
		}
	}

	// A seeking body may trail far behind its goal on purpose, so only an attached body treats a jump as a teleport.
	const bool bTeleported = MaxBodySpeed <= 0.0
		&& FVector::Distance(BodyWorld.GetLocation(), GoalWorld.GetLocation()) > TeleportDistance;
	if (!bInitialized || bReset || bTeleported)
	{
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = 0.0;
		GaitPhase = 0.0;
		DipOffset = DipVelocity = PitchAngle = PitchVelocity = RollAngle = RollVelocity = 0.0;
		for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
		{
			Feet[FootIndex] = FMuleGaitFootState();
			Feet[FootIndex].PlantWorld = BodyWorld.TransformPosition(RestTips[FootIndex]);
		}
		bInitialized = true;
		bWasStepping = false;
		PreviousBrokenLegMask = 0;
		DamageActivity = 0.0;
		bWasDowned = false;
		bWasLeaping = false;
	}
	if (PreviousBrokenLegMask != BrokenLegMask)
	{
		static const FName StumpParents[] = {TEXT("Leg_FL_Lower08"), TEXT("Leg_FR_Lower08"),
			TEXT("Leg_BL_Lower08"), TEXT("Leg_BR_Lower08")};
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			if ((BrokenLegMask & ~PreviousBrokenLegMask & (1 << Index)) == 0) continue;
			const FRigElementKey Parent(StumpParents[Index], ERigElementType::Bone);
			const FVector LocalContact = Hierarchy->GetGlobalTransform(Parent, true)
				.InverseTransformPosition(Ter::MuleRig::GetStumpContactRest(Index));
			FMuleGaitFootState& Foot = Feet[Index];
			Foot.PlantWorld = ToWorld.TransformPosition(Hierarchy->GetGlobalTransform(Parent, false).TransformPosition(LocalContact));
			Foot.bSwinging = false;
			Foot.bNeedsPlant = true;
		}
		PreviousBrokenLegMask = BrokenLegMask;
		bWasStepping = false;
	}

	if (LeapTuck >= 0.0 || StompClosure > 0.0)
	{
		// Airborne: the body rides the goal exactly and the feet hang from it, tucking inward and up by LeapTuck.
		bWasLeaping = true;
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = DamageActivity = Speed = Phase = 0.0;
		bWasStepping = false;
		const double Tuck = FMath::Clamp(LeapTuck, 0.0, 1.0);
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			FVector Tip = RestTips[Index];
			const FVector Tucked = FVector(Tip.X * 0.75, Tip.Y * 0.75, Tip.Z + 70.0);
			Tip = FMath::Lerp(Tip, Tucked, Tuck);
			// Rearing: the front feet come up off the ground and reach forward with the lifted chest.
			if (bFootIsFront[Index])
			{
				if (StompClosure > 0.0)
				{
					Tip = FMath::Lerp(Tip, Ter::MuleRig::GetStompToeTip(Index), StompClosure);
					if (LeapTuck < 0.0)
						Tip.Z += 72.0 * StompClosure * (1.0 - StompClosure);
				}
				const FVector Forward = Planar((RestTips[0] + RestTips[1]) - (RestTips[2] + RestTips[3])).GetSafeNormal();
				const double Lift = FMath::Clamp(FrontLift, 0.0, 2.0);
				Tip += Forward * (40.0 * Lift) + FVector(0, 0, 150.0 * Lift);
			}
			Feet[Index].PlantWorld = GoalWorld.TransformPosition(Tip);
			Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Tip));
			FootFolds[Index] = AnkleCompressions[Index] = 0.0;
		}
		FTransform Pelvis = Hierarchy->GetGlobalTransform(PelvisKey, false) * GoalDelta;
		Pelvis.SetRotation((BodyPresentation.GetRotation() * Pelvis.GetRotation()).GetNormalized());
		Pelvis.AddToTranslation(BodyPresentation.GetTranslation());
		Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
		return;
	}
	if (bWasLeaping)
	{
		// Touchdown: every foot plants around the landed body and the gait resumes from rest.
		// Collapsing straight out of it (rearing into the downed pose) keeps the raised feet as the collapse start.
		bWasLeaping = false;
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = 0.0;
		for (int32 Index = 0; Index < MuleFootCount && DownedTime < 0.0; ++Index)
		{
			Feet[Index].PlantWorld = GoalWorld.TransformPosition(RestTips[Index]);
			Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
		}
	}
	if (DownedTime >= 0.0)
	{
		const double Alpha = FMath::SmoothStep(0.0, 1.1, DownedTime);
		const double Struggle = FMath::SmoothStep(1.1, 1.6, DownedTime);
		if (!bWasDowned)
		{
			for (int32 Index = 0; Index < MuleFootCount; ++Index)
			{
				Feet[Index].LiftWorld = Feet[Index].PlantWorld;
				Feet[Index].LandWorld = GoalWorld.TransformPosition(RestTips[Index]);
				Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
			}
			bWasDowned = true;
		}
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = DamageActivity = Speed = Phase = 0.0;
		bWasStepping = false;
		// A collapsed body that loses power (WakeProgress below 1) can no longer hold its weight:
		// the intact feet slide outward flat on the ground and the struggle dies away. Broken legs keep their stump contact.
		const double LimpWeight = 1.0 - FMath::SmoothStep(0.0, 1.0, FMath::Clamp(WakeProgress, 0.0, 1.0));
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			FVector Target = FMath::Lerp(Feet[Index].LiftWorld, Feet[Index].LandWorld, Alpha);
			FootFolds[Index] = AnkleCompressions[Index] = 0.0;
			if (Index >= 2)
			{
				// Pin the rear contact where it was planted. Small ankle angle changes make the
				// leg solver tremble around that fixed toe instead of scraping or lifting the foot.
				Target = Feet[Index].LiftWorld;
				const double Cycle = DownedTime * 37.0 + (Index == 2 ? 0.0 : 1.7);
				AnkleCompressions[Index] = 0.03 * FMath::Sin(Cycle) * Struggle * (1.0 - LimpWeight);
			}
			if (LimpWeight > 0.0 && (BrokenLegMask & (1 << Index)) == 0)
			{
				FVector Tip = RestTips[Index];
				Tip += Planar(Tip).GetSafeNormal() * 60.0;
				Tip.Z += bFootIsFront[Index] ? 3.75 : 7.0;
				Target = FMath::Lerp(Target, GoalWorld.TransformPosition(Tip), LimpWeight);
				FootFolds[Index] = FMath::Lerp(FootFolds[Index], -1.0, LimpWeight);
			}
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), ToWorld.InverseTransformPosition(Target));
		}
		FTransform Pelvis = Hierarchy->GetGlobalTransform(PelvisKey, false) * GoalDelta;
		Pelvis.SetRotation((BodyPresentation.GetRotation() * Pelvis.GetRotation()).GetNormalized());
		Pelvis.AddToTranslation(BodyPresentation.GetTranslation());
		Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
		return;
	}
	if (WakeProgress < 1.0)
	{
		// Spread the rest contacts outward; draw them back in smoothly as the body rises.
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = 0.0;
		bWasStepping = false;
		DipOffset = DipVelocity = PitchAngle = PitchVelocity = RollAngle = RollVelocity = 0.0;
		const double RestWeight = 1.0 - FMath::SmoothStep(0.0, 1.0, WakeProgress);
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			const bool bBroken = (BrokenLegMask & (1 << Index)) != 0;
			FVector Tip = RestTips[Index];
			if (!bBroken)
			{
				Tip += Planar(Tip).GetSafeNormal() * (45.0 * RestWeight);
				// Extended fore and hind feet have different sole offsets from their standing toe markers.
				Tip.Z += (bFootIsFront[Index] ? 3.75 : 7.0) * RestWeight;
			}
			Feet[Index].PlantWorld = GoalWorld.TransformPosition(Tip);
			Feet[Index].bSwinging = false;
			Feet[Index].bNeedsPlant = false;
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Tip));
			FootFolds[Index] = bBroken ? 0.0 : -RestWeight;
			AnkleCompressions[Index] = 0.0;
		}
		const FVector Up = ToWorld.InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
		FTransform Pelvis = Hierarchy->GetGlobalTransform(PelvisKey, false) * GoalDelta;
		Pelvis.SetRotation((BodyPresentation.GetRotation() * Pelvis.GetRotation()).GetNormalized());
		Pelvis.AddToTranslation(BodyPresentation.GetTranslation() - Up * 187.0 * RestWeight);
		Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
		Speed = Phase = 0.0;
		return;
	}

	// Body motion. Velocity is taken at the rest-foot centroid and yaw rate about world up,
	// so turning in place counts as motion and predicted footholds rotate with the body.
	FVector FootCentroid = FVector::ZeroVector;
	for (const FVector& RestTip : RestTips)
	{
		FootCentroid += RestTip / MuleFootCount;
	}
	double FootRadius = 0.0;
	for (const FVector& RestTip : RestTips)
	{
		FootRadius += Planar(RestTip - FootCentroid).Size() / MuleFootCount;
	}
	const FVector RestForward = Planar(
		(RestTips[0] + RestTips[1]) - (RestTips[2] + RestTips[3])).GetSafeNormal();
	const FVector PreviousPivot = BodyWorld.TransformPosition(FootCentroid);
	const FQuat PreviousRotation = BodyWorld.GetRotation();
	if (MaxBodySpeed > 0.0)
	{
		// Seek: walk the foot centroid toward the goal's at a capped speed and acceleration, braking to
		// stop on it, and turn toward the goal heading (or the travel direction) at a capped rate.
		const FVector GoalPivot = GoalWorld.TransformPosition(FootCentroid);
		const FVector ToGoal = Planar(GoalPivot - PreviousPivot);
		const double GoalDistance = ToGoal.Size();
		const double Acceleration = FMath::Max(BodyAcceleration, 1.0);
		const FVector DesiredVelocity = GoalDistance > 1.0
			? ToGoal / GoalDistance * FMath::Min(MaxBodySpeed, FMath::Sqrt(2.0 * Acceleration * GoalDistance))
			: FVector::ZeroVector;
		BodyVelocity = Planar(BodyVelocity);
		BodyVelocity += (DesiredVelocity - BodyVelocity).GetClampedToMaxSize(Acceleration * DeltaTime);
		FVector NewPivot = PreviousPivot + (BodyVelocity * DeltaTime).GetClampedToMaxSize(FMath::Max(GoalDistance, 0.0));
		NewPivot.Z = GoalPivot.Z;

		const FQuat GoalRotation = GoalWorld.GetRotation();
		const FVector CurrentForward = Planar(PreviousRotation.RotateVector(RestForward)).GetSafeNormal();
		FVector DesiredForward = Planar(GoalRotation.RotateVector(RestForward)).GetSafeNormal();
		if (bFaceMoveDirection && GoalDistance > 0.5 * StrideLength)
		{
			DesiredForward = ToGoal / GoalDistance;
		}
		const double YawError = FMath::Atan2(
			FVector::DotProduct(FVector::UpVector, FVector::CrossProduct(CurrentForward, DesiredForward)),
			FVector::DotProduct(CurrentForward, DesiredForward));
		const double TurnRate = FMath::DegreesToRadians(FMath::Max(MaxTurnRate, 0.0));
		const double TurnAcceleration = TurnRate / TurnRampTime;
		const double DesiredYawRate = FMath::Sign(YawError)
			* FMath::Min(TurnRate, FMath::Sqrt(2.0 * TurnAcceleration * FMath::Abs(YawError)));
		BodyYawRate += FMath::Clamp(
			DesiredYawRate - BodyYawRate, -TurnAcceleration * DeltaTime, TurnAcceleration * DeltaTime);
		double YawStep = BodyYawRate * DeltaTime;
		if (YawStep * YawError > 0.0 && FMath::Abs(YawStep) > FMath::Abs(YawError))
		{
			YawStep = YawError;
		}
		FQuat NewRotation = FQuat(FVector::UpVector, YawStep) * PreviousRotation;
		// Pitch/roll of the goal (component tilt) are taken directly; only heading is rate-limited.
		NewRotation = FQuat::FindBetweenNormals(
			NewRotation.RotateVector(FVector::UpVector), GoalRotation.RotateVector(FVector::UpVector)) * NewRotation;

		BodyWorld.SetRotation(NewRotation.GetNormalized());
		BodyWorld.SetScale3D(GoalWorld.GetScale3D());
		BodyWorld.SetLocation(NewPivot - BodyWorld.TransformVector(FootCentroid));
	}
	else
	{
		const double FollowAlpha = HalfLifeAlpha(DeltaTime, BodyFollowHalfLife);
		BodyWorld.SetLocation(FMath::Lerp(BodyWorld.GetLocation(), GoalWorld.GetLocation(), FollowAlpha));
		BodyWorld.SetRotation(FQuat::Slerp(BodyWorld.GetRotation(), GoalWorld.GetRotation(), FollowAlpha).GetNormalized());
		BodyWorld.SetScale3D(GoalWorld.GetScale3D());
	}
	const FVector Pivot = BodyWorld.TransformPosition(FootCentroid);
	if (MaxBodySpeed <= 0.0 && DeltaTime > 0.0)
	{
		const double SmoothAlpha = HalfLifeAlpha(DeltaTime, VelocitySmoothingHalfLife);
		BodyVelocity = FMath::Lerp(BodyVelocity, (Pivot - PreviousPivot) / DeltaTime, SmoothAlpha);
		FQuat YawDelta = BodyWorld.GetRotation() * PreviousRotation.Inverse();
		YawDelta.EnforceShortestArcWith(FQuat::Identity);
		const double InstantYawRate = 2.0 * FMath::Atan2(YawDelta.Z, YawDelta.W) / DeltaTime;
		BodyYawRate = FMath::Lerp(BodyYawRate, InstantYawRate, SmoothAlpha);
	}
	const FVector PlanarVelocity = Planar(BodyVelocity);
	Speed = PlanarVelocity.Size();
	const double EffectiveSpeed = FMath::Sqrt(FMath::Square(Speed) + FMath::Square(BodyYawRate * FootRadius));

	// World position of a rest foothold if the body keeps its current velocity and yaw rate for Time.
	auto PredictFoothold = [&](const FVector& RestTip, const double Time)
	{
		const FVector Current = BodyWorld.TransformPosition(RestTip);
		return Pivot + FQuat(FVector::UpVector, BodyYawRate * Time).RotateVector(Current - Pivot) + PlanarVelocity * Time;
	};

	const bool bMoving = EffectiveSpeed > MinMoveSpeed;
	DamageActivity = FMath::Lerp(DamageActivity, BrokenLegMask != 0 && bMoving ? 1.0 : 0.0,
		HalfLifeAlpha(DeltaTime, bMoving ? 0.12 : 0.3));
	int32 BrokenFoot = INDEX_NONE;
	for (int32 Index = 0; Index < MuleFootCount; ++Index)
	{
		if ((BrokenLegMask & (1 << Index)) == 0) continue;
		BrokenFoot = Index;
		FMuleGaitFootState& Foot = Feet[Index];
		if (!bMoving && (Foot.bNeedsPlant || Foot.bSwinging))
		{
			// Lower the visible cut end to its ground contact, then keep it planted while idle.
			if (Foot.bSwinging)
				Foot.PlantWorld = ToWorld.TransformPosition(FootTargets[Index].GetLocation());
			const FVector Ground = BodyWorld.TransformPosition(RestTips[Index]);
			Foot.PlantWorld = FMath::Lerp(Foot.PlantWorld, Ground, HalfLifeAlpha(DeltaTime, 0.18));
			Foot.bSwinging = false;
			Foot.bNeedsPlant = FVector::DistSquared(Foot.PlantWorld, Ground) > 0.25;
			if (!Foot.bNeedsPlant) Foot.PlantWorld = Ground;
		}
	}

	bool bAnySwinging = false;
	double Drift[MuleFootCount];
	int32 MostDriftedFoot = 0;
	for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
	{
		const FMuleGaitFootState& Foot = Feet[FootIndex];
		bAnySwinging |= Foot.bSwinging;
		const FVector Offset = Foot.PlantWorld - BodyWorld.TransformPosition(RestTips[FootIndex]);
		Drift[FootIndex] = Foot.bSwinging || (!bMoving && (BrokenLegMask & (1 << FootIndex)) != 0)
			? 0.0 : Planar(Offset).Size();
		if (Drift[FootIndex] > Drift[MostDriftedFoot])
		{
			MostDriftedFoot = FootIndex;
		}
	}

	// Cycle timing: shorten the cycle with speed so a cycle covers at most StrideLength, and shorten
	// it further (down to half of CycleTimeMin) while a planted foot is beyond MaxFootOffset.
	const double MaxCycle = FMath::Max(CycleTimeMin, CycleTimeMax);
	const double MinCycle = FMath::Max(FMath::Min(CycleTimeMin, CycleTimeMax), 0.1);
	const double Urgency = FMath::Max(1.0, Drift[MostDriftedFoot] / FMath::Max(MaxFootOffset, 1.0));
	const double CycleTime = FMath::Max(
		(EffectiveSpeed > UE_DOUBLE_KINDA_SMALL_NUMBER
			? FMath::Clamp(StrideLength / EffectiveSpeed, MinCycle, MaxCycle)
			: MaxCycle) / Urgency,
		0.5 * MinCycle);
	const double Duty = FMath::Clamp(DutyFactor, 0.75, 0.95);
	const double SwingFraction = 1.0 - Duty;
	const double StanceTime = Duty * CycleTime;
	const bool bShouldStep = bMoving || bAnySwinging || Drift[MostDriftedFoot] > IdleStepTolerance;
	if (bShouldStep && !bWasStepping && !bAnySwinging)
	{
		// Resume with the most displaced foot exactly at the start of its swing window.
		GaitPhase = FootPhaseOffsets[bMoving && BrokenFoot != INDEX_NONE ? BrokenFoot : MostDriftedFoot];
	}
	bWasStepping = bShouldStep;
	if (bShouldStep && DeltaTime > 0.0)
	{
		GaitPhase = FMath::Frac(GaitPhase + DeltaTime / CycleTime);
	}
	Phase = GaitPhase;

	const double Omega = UE_DOUBLE_TWO_PI * FMath::Max(BodySpringFrequency, 0.1);
	const double CompressTime = FMath::Max(LandingCompressTime, 0.01);
	const double RecoverTime = FMath::Max(LandingRecoverTime, 0.01);
	const double ImpulseScale = 1.0 / SpringPeakPerUnitVelocity(Omega, BodySpringDamping);
	double RollTarget = 0.0;
	double DamageDipTarget = 0.0;
	double DamagePitchTarget = 0.0;
	double DamageRollTarget = 0.0;
	if (BrokenFoot != INDEX_NONE)
	{
		// Weight transfers onto the stump late in its reach, then the other feet catch the body.
		const double SupportPhase = FMath::Frac(GaitPhase - FootPhaseOffsets[BrokenFoot]);
		const double Failure = FMath::SmoothStep(0.12, 0.28, SupportPhase)
			* (1.0 - FMath::SmoothStep(0.43, 0.82, SupportPhase)) * DamageActivity;
		DamageDipTarget = -17.5 * DamageActivity - 32.5 * Failure;
		DamagePitchTarget = (bFootIsFront[BrokenFoot] ? -1.0 : 1.0) * FMath::DegreesToRadians(5.0) * Failure;
		DamageRollTarget = (bFootIsLeft[BrokenFoot] ? 1.0 : -1.0) * FMath::DegreesToRadians(8.5) * Failure;
	}


	for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
	{
		FMuleGaitFootState& Foot = Feet[FootIndex];
		const bool bBroken = (BrokenLegMask & (1 << FootIndex)) != 0;
		const double FootPhase = FMath::Frac(GaitPhase - FootPhaseOffsets[FootIndex]);
		const bool bInWindow = FootPhase < SwingFraction;

		if (Foot.bSwinging && !bInWindow)
		{
			Foot.bSwinging = false;
			Foot.PlantWorld = Foot.LandWorld;
			Foot.TimeSinceLanding = 0.0;
			Foot.bNeedsPlant = false;
			bLandedThisFrame = true;
			LastLandedFoot = FootIndex;
			LastLandingWorld = Foot.PlantWorld;
			++LandingEvents;
			DipVelocity -= LandingDipDepth * (bBroken ? 1.4 : 1.0) * ImpulseScale;
			PitchVelocity += (bFootIsFront[FootIndex] ? -1.0 : 1.0)
				* FMath::DegreesToRadians(LandingPitchAngle) * (bBroken ? 1.2 : 1.0) * ImpulseScale;
			if (bBroken) RollVelocity += (bFootIsLeft[FootIndex] ? 1.0 : -1.0)
				* FMath::DegreesToRadians(SwingRollAngle * 0.75) * ImpulseScale;
		}
		else if (!Foot.bSwinging && bInWindow && bShouldStep && (!bBroken || bMoving))
		{
			// Idle feet already near rest skip their turn; never start with too little window left.
			const bool bSettled = !bMoving && !Foot.bNeedsPlant && Drift[FootIndex] < IdleStepTolerance * 0.5;
			if (!bSettled && SwingFraction - FootPhase > 0.2 * SwingFraction)
			{
				Foot.bSwinging = true;
				Foot.SwingStartPhase = FootPhase;
				Foot.LiftWorld = Foot.PlantWorld;
				Foot.LandWorld = Foot.PlantWorld;
			}
		}

		FVector FootWorld = Foot.PlantWorld;
		if (Foot.bSwinging)
		{
			const double S = FMath::Clamp(
				(FootPhase - Foot.SwingStartPhase) / FMath::Max(SwingFraction - Foot.SwingStartPhase, UE_DOUBLE_SMALL_NUMBER),
				0.0,
				1.0);
			if (S < SlamStart)
			{
				// Land at the rest foothold of the predicted body (translation and yaw), leading by half
				// the stance travel so the foot passes under its rest placement mid-stance.
				const double RemainingTime = (SwingFraction - FootPhase) * CycleTime;
				const FVector Neutral = PredictFoothold(RestTips[FootIndex], RemainingTime);
				const FVector Lead = Planar(PredictFoothold(RestTips[FootIndex], RemainingTime + 0.5 * StanceTime) - Neutral)
					.GetClampedToMaxSize(0.5 * Duty * StrideLength * (bBroken ? 0.45 : FMath::Lerp(1.0, 0.55, DamageActivity)));
				Foot.LandWorld = Neutral + Lead;
				const double StepDistance = Planar(Foot.LandWorld - Foot.LiftWorld).Size();
				Foot.StepHeight = Foot.bNeedsPlant ? 0.0 : FMath::Lerp(
					StepHeightMin,
					StepHeightMax,
					FMath::Clamp(StepDistance / FMath::Max(StrideLength, 1.0), 0.0, 1.0)) * (bBroken ? 0.15 : FMath::Lerp(1.0, 0.12, DamageActivity));
			}

			const double Vertical = SwingVertical(S);
			FootWorld = FMath::Lerp(Foot.LiftWorld, Foot.LandWorld, SwingHorizontal(S));
			FootWorld.Z += Foot.StepHeight * Vertical;
			FootFolds[FootIndex] = SwingFold(S, FootExtend, LandingFold);
			AnkleCompressions[FootIndex] = 0.0;
			RollTarget += (bFootIsLeft[FootIndex] ? -1.0 : 1.0) * Vertical;
		}
		else
		{
			FootFolds[FootIndex] = LandingFold * (1.0 - FMath::SmoothStep(0.0, StanceFoldRelaxTime, Foot.TimeSinceLanding));
			AnkleCompressions[FootIndex] = LandingCompression(Foot.TimeSinceLanding, CompressTime, RecoverTime);
			Foot.TimeSinceLanding += DeltaTime;
		}

		FootTargets[FootIndex] = FTransform(
			GoalDelta.GetRotation(),
			ToWorld.InverseTransformPosition(FootWorld));
	}

	LandedFootIndex = LastLandedFoot;
	LandedFootLocation = LastLandingWorld;
	LandingCounter = LandingEvents;

	// Body: follow the smoothed goal, then landing dip, pitch bounce, and swing roll.
	if (DeltaTime > 0.0)
	{
		StepSpring(DipOffset, DipVelocity, DamageDipTarget, Omega, BodySpringDamping, DeltaTime);
		StepSpring(PitchAngle, PitchVelocity, DamagePitchTarget, Omega, BodySpringDamping, DeltaTime);
		StepSpring(RollAngle, RollVelocity, RollTarget * FMath::DegreesToRadians(SwingRollAngle) + DamageRollTarget, Omega, BodySpringDamping, DeltaTime);
	}

	const FTransform BodyDelta = BodyWorld.GetRelativeTransform(ToWorld);
	const FVector Forward = BodyDelta.GetRotation().RotateVector(RestForward);
	const FVector Up = ToWorld.InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
	const FVector Left = FVector::CrossProduct(Forward, Up).GetSafeNormal();

	FTransform Pelvis = Hierarchy->GetGlobalTransform(PelvisKey, false) * BodyDelta;
	// +Pitch about Left raises the front; +Roll about Forward lowers the left side.
	const FQuat Sway = FQuat(Left, PitchAngle) * FQuat(Forward, RollAngle);
	Pelvis.SetRotation((BodyPresentation.GetRotation() * Sway * Pelvis.GetRotation()).GetNormalized());
	Pelvis.AddToTranslation(Up * DipOffset + BodyPresentation.GetTranslation());
	Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
}
