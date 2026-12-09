// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleGait.h"

#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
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
	constexpr double RearWalkingOffset = 25.0;
	using Ter::MuleRig::HindStepTrigger;
	using Ter::MuleRig::HindStepLead;
	using Ter::MuleRig::HindStepDuration;
	using Ter::MuleRig::HindStepHeight;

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
	namespace Sweep = Ter::MuleRig::Sweep;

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
		// At sweep entry and after replanting, the gait already owns the contacts.
		// Recapturing the solved toes would apply the ground IK offset twice.
		const bool bCaptureOnResume = bReset && (SweepTime < 0.0 || (SweepTime >= Sweep::Launch && SweepTime < Sweep::LeftPlanted));
		for (int32 FootIndex = 0; FootIndex < MuleFootCount; ++FootIndex)
		{
			Feet[FootIndex] = FMuleGaitFootState();
			Feet[FootIndex].PlantWorld = BodyWorld.TransformPosition(RestTips[FootIndex]);
			Feet[FootIndex].bCapturePlantOnResume = bCaptureOnResume;
		}
		bInitialized = true;
		bWasStepping = false;
		DamageActivity = 0.0;
		AttackState = FMuleGaitAttackState();
		ComboLandingProgress = 1.0;
	}
	const bool bJumpReturn = LeapTuck == BakedJumpReturn;
	if (bJumpReturn || (!bReset && Feet[0].bCapturePlantOnResume))
	{
		AttackState.bSettlingJump = bJumpReturn;
		if (bJumpReturn) AttackState.PreviousBrokenLegMask = BrokenLegMask;
		static const FName FootControls[] = {TEXT("CTRL_Foot_FL"), TEXT("CTRL_Foot_FR"), TEXT("CTRL_Foot_BL"), TEXT("CTRL_Foot_BR")};
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			Feet[Index].bCapturePlantOnResume = false;
			const FRigElementKey Control(FootControls[Index], ERigElementType::Control);
			if (Hierarchy->GetIndex(Control) != INDEX_NONE)
				Feet[Index].PlantWorld = ToWorld.TransformPosition(Hierarchy->GetGlobalTransform(Control, false).GetLocation());
			Feet[Index].LiftWorld = Feet[Index].LandWorld = Feet[Index].PlantWorld;
			Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
		}
	}
	if (AttackState.PreviousBrokenLegMask != BrokenLegMask)
	{
		static const FName StumpParents[] = {TEXT("Leg_FL_Lower08"), TEXT("Leg_FR_Lower08"),
			TEXT("Leg_BL_Lower08"), TEXT("Leg_BR_Lower08")};
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			if ((BrokenLegMask & ~AttackState.PreviousBrokenLegMask & (1 << Index)) == 0) continue;
			const FRigElementKey Parent(StumpParents[Index], ERigElementType::Bone);
			const FVector LocalContact = Hierarchy->GetGlobalTransform(Parent, true)
				.InverseTransformPosition(Ter::MuleRig::GetStumpContactRest(Index));
			FMuleGaitFootState& Foot = Feet[Index];
			Foot.PlantWorld = ToWorld.TransformPosition(Hierarchy->GetGlobalTransform(Parent, false).TransformPosition(LocalContact));
			if (AttackState.bWasCombo) Foot.LiftWorld = Foot.LandWorld = Foot.PlantWorld;
			Foot.bSwinging = false;
			Foot.bNeedsPlant = true;
		}
		AttackState.PreviousBrokenLegMask = BrokenLegMask;
		bWasStepping = false;
	}

	const bool bHeavyPlant = StompClosure <= -1.0;
	const bool bSweepStance = SweepTime >= 0.0 && SweepTime < Sweep::Launch;
	const double StampSequenceTime = bSweepStance ? SweepTime : ComboStompTime;
	const bool bCombo = StampSequenceTime >= 0.0;
	const bool bStationaryStomp = StompClosure > 0.0 || bHeavyPlant || bCombo;
	if (bStationaryStomp || LeapTuck >= 0.0 || DownedTime >= 0.0)
		AttackState.bSettlingJump = false;
	double& StationaryStompTime = AttackState.StationaryStompTime;
	const bool bRestartingCombo = bCombo && AttackState.bWasCombo && StampSequenceTime < StationaryStompTime;
	const bool bStartingStomp = bStationaryStomp && (StationaryStompTime < 0.0 || bHeavyPlant != AttackState.bWasHeavyPlant
		|| bCombo != AttackState.bWasCombo || bRestartingCombo);
	const bool bWasLandingCombo = ComboLandingProgress < 1.0;
	if (bCombo || bHeavyPlant || DownedTime >= 0.0 || WakeProgress < 1.0)
		ComboLandingProgress = 1.0;
	else if (AttackState.bWasCombo && SweepTime < 0.0 && StationaryStompTime + DeltaTime < Ter::MuleRig::ComboStomp::End - 0.001)
	{
		ComboLandingProgress = 0.0;
		for (FMuleGaitFootState& Foot : Feet) Foot.PlantWorld = Foot.LandWorld;
	}
	else if (ComboLandingProgress < 1.0)
		ComboLandingProgress = FMath::Min(1.0, ComboLandingProgress + DeltaTime / 0.24);
	AttackState.bWasCombo = bCombo;
	if (bCombo) AttackState.LastComboBody = BodyPresentation;
	FTransform BodyPose = BodyPresentation;
	if (ComboLandingProgress < 1.0)
		BodyPose.Blend(AttackState.LastComboBody, BodyPresentation, FMath::SmoothStep(0.0, 1.0, ComboLandingProgress));
	if (AttackState.bWasHeavyPlant && !bHeavyPlant)
	{
		AttackState.bSettlingHeavyPlant = true;
		for (FMuleGaitFootState& Foot : Feet) Foot.LiftWorld = Foot.PlantWorld;
	}
	AttackState.bWasHeavyPlant = bHeavyPlant;
	if (bCombo) StationaryStompTime = StampSequenceTime;
	else if (bHeavyPlant) StationaryStompTime = -1.0 - StompClosure;
	else StationaryStompTime = bStationaryStomp ? (bStartingStomp ? 0.0 : StationaryStompTime + DeltaTime) : -1.0;
	const bool bJumpBracing = LeapTuck == JumpBrace;
	if (bJumpBracing) AttackState.JumpStanceWeight = 1.0;
	else if (LeapTuck < 0.0 || bStationaryStomp || FrontLift > 0.0) AttackState.JumpStanceWeight = 0.0;
	if (LeapTuck >= 0.0 || bStationaryStomp || JumpLandingTime >= 0.0)
	{
		// A stationary stomp keeps its support contacts for the gait handoff; an airborne leap replants on landing.
		AttackState.bWasLeaping = !bStationaryStomp;
		AttackState.bSettlingHeavyPlant = false;
		BodyWorld = GoalWorld;
		BodyVelocity = FVector::ZeroVector;
		BodyYawRate = DamageActivity = Speed = Phase = 0.0;
		bWasStepping = false;
		const double AirSpread = FMath::Clamp(LeapTuck, 0.0, 1.0);
		const FVector Forward = Planar((RestTips[0] + RestTips[1]) - (RestTips[2] + RestTips[3])).GetSafeNormal();
		const double Lift = FMath::Clamp(FrontLift, 0.0, 2.0);
		const double Preload = FMath::Clamp(-BodyPose.GetTranslation().Z / 20.0, 0.0, 1.0);
		// Returning to the landing footprint must not restore the old launch stance.
		AttackState.JumpStanceWeight = FMath::Min(AttackState.JumpStanceWeight, 1.0 - AirSpread);
		const FVector Extension = FVector::UpVector * (BodyPose.GetTranslation().Z - JumpReleaseHeight);
		// Keep part of the clearance in reserve for the final downward stroke.
		const double HullLift = FMath::Clamp(BodyPose.GetTranslation().Z / JumpReleaseHeight, 0.0, 1.0);
		const double SoleLift = AirSpread * FMath::Lerp(0.45, 1.0, HullLift);
		if (bStartingStomp) AttackState.HeavyPlantGoal = GoalWorld;
		// A turning heavy plant steps its hind legs: once the front toes are off the floor, step the hind foot that has
		// drifted farthest from its stance under the turning body; it lands past the stance by HindStepLead.
		// One hind foot swings at a time. The sweep's flurry steps and its windup turn step them the same way,
		// finishing before the lunge, and so do the combo's stepping strikes until the combo ends; a hind foot the
		// stroke is already kicking up waits for its kick to end.
		const bool bHeavyPlantTurning = bHeavyPlant
			&& StationaryStompTime >= Ter::MuleRig::HeavyPlant::LegPoseTime(Ter::MuleRig::HeavyPlant::FrontPushEnd)
			&& StationaryStompTime <= Ter::MuleRig::HeavyPlant::LegPoseTime(Ter::MuleRig::HeavyPlant::MotionTime(
				Ter::MuleRig::HeavyPlant::ApexPlayback + Ter::MuleRig::HeavyPlant::AimFollowThrough * Ter::MuleRig::HeavyPlant::PlayRate)) + 0.01;
		const bool bSweepStepping = bSweepStance && SweepTime >= Sweep::StampTimes[1] - 0.50 && SweepTime + HindStepDuration <= Sweep::Launch;
		namespace Combo = Ter::MuleRig::ComboStomp;
		const bool bComboStepping = bCombo && SweepTime < 0.0 && ComboStompTime >= Combo::WeightTransfer
			&& ComboStompTime + HindStepDuration <= Combo::End;
		if ((bHeavyPlantTurning || bSweepStepping || bComboStepping) && !bStartingStomp && Feet[2].HindStepTime < 0.0 && Feet[3].HindStepTime < 0.0)
		{
			int32 Stepper = INDEX_NONE;
			double Drift = HindStepTrigger;
			const double KickTime = bSweepStepping ? (SweepTime < Sweep::LastStamp ? Sweep::StampSourceTime(SweepTime) : -1.0)
				: bComboStepping ? ComboStompTime : -1.0;
			for (int32 Index = 2; Index < MuleFootCount; ++Index)
			{
				if ((BrokenLegMask & (1 << Index)) != 0) continue;
				if (!Combo::RearFootOffset(Index, KickTime).IsNearlyZero(1.0)) continue;
				const double FootDrift = Planar(Feet[Index].LandWorld - GoalWorld.TransformPosition(Feet[Index].HindHome)).Size();
				if (FootDrift > Drift)
				{
					Drift = FootDrift;
					Stepper = Index;
				}
			}
			if (Stepper != INDEX_NONE)
			{
				Feet[Stepper].LiftWorld = Feet[Stepper].LandWorld;
				Feet[Stepper].HindStepTime = 0.0;
			}
		}
		// Advance a stepping hind foot. The swing lands past the stance under the body as it is now, in the direction
		// the body moved. Returns how far into its swing the foot is, for unloading its ankle.
		const auto StepHind = [&](FMuleGaitFootState& Foot, const int32 Index, FVector& TipWorld)
		{
			FVector Home = GoalWorld.TransformPosition(Foot.HindHome);
			Home += Planar(Home - Foot.LiftWorld).GetSafeNormal() * HindStepLead;
			Foot.HindStepTime += DeltaTime;
			const double Alpha = FMath::Min(Foot.HindStepTime / HindStepDuration, 1.0);
			if (Alpha >= 1.0)
			{
				Foot.LiftWorld = Foot.LandWorld = TipWorld = Home;
				Foot.HindStepTime = -1.0;
				bLandedThisFrame = true;
				LastLanding.Foot = LandedFootIndex = Index;
				LastLanding.WorldLocation = LandedFootLocation = Home;
				LandingCounter = ++LastLanding.Count;
				return 0.0;
			}
			TipWorld = FMath::Lerp(Foot.LiftWorld, Home, FMath::SmoothStep(0.0, 1.0, Alpha))
				+ FVector::UpVector * (HindStepHeight * 4.0 * Alpha * (1.0 - Alpha));
			return FMath::SmoothStep(0.0, 0.2, Alpha) * (1.0 - FMath::SmoothStep(0.8, 1.0, Alpha));
		};
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			FMuleGaitFootState& Foot = Feet[Index];
			if (bStationaryStomp)
			{
				if (bStartingStomp)
				{
					// Preserve the exact stance. A foot caught in a walking step finishes planting directly below it.
					const double GroundZ = bRestartingCombo || bWasLandingCombo ? Foot.LandWorld.Z : Foot.PlantWorld.Z;
					Foot.LiftWorld = Foot.bSwinging ? ToWorld.TransformPosition(FootTargets[Index].GetLocation()) : Foot.PlantWorld;
					Foot.LandWorld = Foot.LiftWorld;
					Foot.LandWorld.Z = GroundZ;
					Foot.bSwinging = Foot.bNeedsPlant = false;
					Foot.TimeSinceLanding = 0.0;
					Foot.HindHome = GoalWorld.InverseTransformPosition(Foot.LandWorld);
					Foot.HindStepTime = -1.0;
				}
				FVector TipWorld = FMath::Lerp(Foot.LiftWorld, Foot.LandWorld, FMath::SmoothStep(0.0, 0.12, StationaryStompTime));
				if (bCombo)
				{
					// The planted hind leg drives the chassis. Only lift its partner when both can support the return.
					FVector Offset = FVector::ZeroVector;
					if (Index >= 2 && (BrokenLegMask & 12) == 0 && SweepTime < Sweep::LastStamp)
						Offset = Ter::MuleRig::ComboStomp::RearFootOffset(Index, bSweepStance ? Sweep::StampSourceTime(SweepTime) : ComboStompTime);
					const double HindSwing = Index >= 2 && Foot.HindStepTime >= 0.0 ? StepHind(Foot, Index, TipWorld) : 0.0;
					if (Index < 2 && SweepTime < 0.0 && !bStartingStomp && ComboStompTime >= Ter::MuleRig::ComboStomp::ImpactTimes[1])
					{
						// Once both striking arms own their contacts, this is only the stance they return to. Keep it under the
						// body the strikes stepped forward, at the floor height it was planted on. Before that the left arm still
						// stands on it, so it stays where it was planted.
						const double GroundZ = Foot.LandWorld.Z;
						Foot.LiftWorld = Foot.LandWorld = TipWorld = GoalWorld.TransformPosition(Foot.HindHome);
						Foot.LiftWorld.Z = Foot.LandWorld.Z = TipWorld.Z = GroundZ;
					}
					Foot.PlantWorld = TipWorld + GoalWorld.TransformVector(Offset);
					FootTargets[Index] = FTransform(GoalDelta.GetRotation(), ToWorld.InverseTransformPosition(Foot.PlantWorld));
					FootFolds[Index] = FMath::Lerp(-0.50 * FMath::Clamp(Offset.Z / 110.0, 0.0, 1.0), -FootExtend, HindSwing);
					AnkleCompressions[Index] = 0.0;
					Foot.TimeSinceLanding = StanceFoldRelaxTime + LandingCompressTime + LandingRecoverTime;
					continue;
				}
				if (bHeavyPlant)
				{
					using namespace Ter::MuleRig::HeavyPlant;
					double HindSwing = 0.0;
					if (bFootIsFront[Index] && !bStartingStomp && StationaryStompTime > LegPoseTime(FrontPushEnd))
					{
						// Carry the released toes' floor reference with a homing body so the rising arms do not trail back.
						Foot.LiftWorld = GoalWorld.TransformPosition(AttackState.HeavyPlantGoal.InverseTransformPosition(Foot.LiftWorld));
						Foot.LandWorld = GoalWorld.TransformPosition(AttackState.HeavyPlantGoal.InverseTransformPosition(Foot.LandWorld));
						TipWorld = FMath::Lerp(Foot.LiftWorld, Foot.LandWorld, FMath::SmoothStep(0.0, 0.12, StationaryStompTime));
					}
					else if (!bFootIsFront[Index] && Foot.HindStepTime >= 0.0)
						HindSwing = StepHind(Foot, Index, TipWorld);
					const FVector Entry = GoalWorld.InverseTransformPosition(TipWorld);
					const FVector Tip = ToeTarget(Index, StationaryStompTime, Entry, RestTips[Index]);
					Foot.PlantWorld = GoalWorld.TransformPosition(Tip);
					FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Tip));
					AnkleCompressions[Index] = AnkleLoad(StationaryStompTime, Index) * (1.0 - HindSwing);
					FootFolds[Index] = FMath::Lerp(FootFold(StationaryStompTime, Index), -FootExtend, HindSwing);
					Foot.TimeSinceLanding = StanceFoldRelaxTime + LandingCompressTime + LandingRecoverTime;
					continue;
				}
				double Fold = 0.0;
				double Compression = LeapTuck >= 0.0 ? 0.50 * Preload + 0.38 * FMath::Min(Lift, 1.0) : 0.0;
				if (bFootIsFront[Index])
				{
					const FVector Impact = GoalWorld.TransformPosition(Ter::MuleRig::GetStompToeTip(Index));
					if (LeapTuck >= 0.0)
					{
						TipWorld = FMath::Lerp(TipWorld, Impact, StompClosure)
							+ GoalWorld.TransformVector((Forward * 40.0 + FVector::UpVector * 150.0) * Lift);
						Compression = 0.32 * Preload * (1.0 - FMath::Min(Lift, 1.0));
						Fold = -0.28 * FMath::Min(Lift, 1.0);
						Foot.TimeSinceLanding = 0.0;
					}
					else
					{
						// Absorb the blow with planted toes. Then lift and set down one toe while the other still bears weight.
						const double Open = 1.0 - StompClosure;
						const double Step = Index == 1 ? FMath::SmoothStep(0.0, 0.5, Open) : FMath::SmoothStep(0.5, 1.0, Open);
						const double Arc = 16.0 * FMath::Square(Step * (1.0 - Step));
						TipWorld = FMath::Lerp(Impact, GoalWorld.TransformPosition(RestTips[Index]), Step)
							+ GoalWorld.TransformVector(FVector::UpVector * (34.0 * Arc));
						Compression = LandingCompression(Foot.TimeSinceLanding, 0.075, 0.18);
						Fold = 0.52 * Compression - 0.20 * Arc;
						Foot.TimeSinceLanding += DeltaTime;
					}
				}
				else
				{
					Foot.TimeSinceLanding = StanceFoldRelaxTime + LandingCompressTime + LandingRecoverTime;
				}
				Foot.PlantWorld = TipWorld;
				FootTargets[Index] = FTransform(GoalDelta.GetRotation(), ToWorld.InverseTransformPosition(TipWorld));
				FootFolds[Index] = Fold;
				AnkleCompressions[Index] = Compression;
				continue;
			}
			FVector Tip = RestTips[Index];
			// Bring the unweighted soles toward the hips as the airborne hinges gather.
			Tip.X += (bFootIsLeft[Index] ? -25.0 : 25.0) * AirSpread;
			Tip.Y += (bFootIsFront[Index] ? -20.0 : 20.0) * AirSpread;
			Tip.Z += (bFootIsFront[Index] ? 116.0 : 100.0) * SoleLift;
			if (JumpLandingTime > -1.0)
			{
				// Share the main strike. Only its last few centimeters differ between soles.
				const double TimeLeft = FMath::Max(0.0, JumpContactTimes[Index] - FMath::Max(JumpLandingTime, 0.0));
				Tip.Z += 155.0 * TimeLeft * (1.0 - AirSpread);
			}
			// Rearing: the front feet come up off the ground and reach forward with the lifted chest.
			if (bFootIsFront[Index])
			{
				Tip += Forward * (40.0 * Lift) + FVector(0, 0, 150.0 * Lift);
			}
			Tip += (Foot.JumpContactOffset + Extension) * AttackState.JumpStanceWeight;
			Foot.PlantWorld = GoalWorld.TransformPosition(Tip);
			Foot.bSwinging = Foot.bNeedsPlant = false;
			FootTargets[Index] = FTransform(GoalDelta.GetRotation(), GoalDelta.TransformPosition(Tip));
			FootFolds[Index] = 0.0;
			AnkleCompressions[Index] = 0.0;
		}
		if (bHeavyPlant) AttackState.HeavyPlantGoal = GoalWorld;
		FTransform Pelvis = Hierarchy->GetGlobalTransform(PelvisKey, false) * GoalDelta;
		if (bStationaryStomp)
		{
			// Carry the last walking suspension pose into the brace, then hand a settled chassis back to the gait.
			const double Carry = 1.0 - FMath::SmoothStep(0.0, 0.12, StationaryStompTime);
			if (Carry > 0.0)
			{
				const FVector Up = ToWorld.InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
				const FVector RigForward = GoalDelta.GetRotation().RotateVector(Forward);
				const FVector Left = FVector::CrossProduct(RigForward, Up).GetSafeNormal();
				Pelvis.SetRotation(FQuat(Left, PitchAngle * Carry) * FQuat(RigForward, RollAngle * Carry) * Pelvis.GetRotation());
				Pelvis.AddToTranslation(Up * (DipOffset * Carry));
			}
			else
			{
				DipOffset = DipVelocity = PitchAngle = PitchVelocity = RollAngle = RollVelocity = 0.0;
			}
		}
		Pelvis.SetRotation((BodyPose.GetRotation() * Pelvis.GetRotation()).GetNormalized());
		Pelvis.AddToTranslation(BodyPose.GetTranslation());
		Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
		return;
	}
	if (AttackState.bWasLeaping)
	{
		// Touchdown: every foot plants around the landed body and the gait resumes from rest.
		// Collapsing straight out of it (rearing into the downed pose) keeps the raised feet as the collapse start.
		AttackState.bWasLeaping = false;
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
		AttackState.bSettlingHeavyPlant = false;
		const double Alpha = FMath::SmoothStep(0.0, 1.1, DownedTime);
		const double Struggle = FMath::SmoothStep(1.1, 1.6, DownedTime);
		if (AttackState.PreviousDownedTime < 0.0)
		{
			for (int32 Index = 0; Index < MuleFootCount; ++Index)
			{
				Feet[Index].LiftWorld = Feet[Index].PlantWorld;
				Feet[Index].LandWorld = GoalWorld.TransformPosition(RestTips[Index]);
				Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
			}
		}
		if (DownedTime < AttackState.PreviousDownedTime)
		{
			// Recovery rewinds the collapse clock, but the broken front contacts must not rewind into the air.
			for (int32 Index = 0; Index < 2; ++Index)
			{
				if ((BrokenLegMask & (1 << Index)) == 0) continue;
				Feet[Index].LiftWorld = Feet[Index].PlantWorld = Feet[Index].LandWorld;
				Feet[Index].bSwinging = Feet[Index].bNeedsPlant = false;
			}
		}
		AttackState.PreviousDownedTime = DownedTime;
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
	AttackState.PreviousDownedTime = -1.0;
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
	const bool bLoweringAfterHeavyPlant = AttackState.bSettlingHeavyPlant;
	if (bLoweringAfterHeavyPlant)
	{
		// An interrupted lift can hand airborne toes directly back to idle. Finish lowering them in place.
		AttackState.bSettlingHeavyPlant = false;
		for (int32 Index = 0; Index < MuleFootCount; ++Index)
		{
			FMuleGaitFootState& Foot = Feet[Index];
			if (Foot.bSwinging || (BrokenLegMask & (1 << Index)) != 0) continue;
			const double DropSpeed = FMath::Max(650.0, FMath::Abs(Foot.LiftWorld.Z - Foot.LandWorld.Z) / 0.45);
			Foot.PlantWorld.Z = FMath::FInterpConstantTo(Foot.PlantWorld.Z, Foot.LandWorld.Z, DeltaTime, DropSpeed);
			AttackState.bSettlingHeavyPlant |= !FMath::IsNearlyEqual(Foot.PlantWorld.Z, Foot.LandWorld.Z);
		}
	}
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
	auto WalkingRestTip = [&](const int32 FootIndex)
	{
		return RestTips[FootIndex] - (FootIndex >= 2 ? RestForward * RearWalkingOffset : FVector::ZeroVector);
	};
	const FVector PreviousPivot = BodyWorld.TransformPosition(FootCentroid);
	const FQuat PreviousRotation = BodyWorld.GetRotation();
	// Once the front armor is gone the carrier drives its own escape speed and turn.
	// Follow that component using the existing half-life; a second speed cap leaves the rendered hull metres behind its capsule.
	const bool bEscaping = (BrokenLegMask & 3) == 3;
	const bool bSeekBody = MaxBodySpeed > 0.0 && !bEscaping;
	if (bSeekBody)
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
	if (!bSeekBody && DeltaTime > 0.0)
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
	// Keep front steps on their own side of the visible body's heading, including stationary aim yaw.
	const FVector FrontRestCenter = (RestTips[0] + RestTips[1]) * 0.5;
	const FVector RestSide = Planar(RestTips[0] - RestTips[1]).GetSafeNormal();
	const double FrontHalfWidth = Planar(RestTips[0] - RestTips[1]).Size() * 0.5;
	const FQuat AimYaw(FVector::UpVector, FMath::DegreesToRadians(BodyPose.Rotator().Yaw));
	const FQuat StanceRotation = ToWorld.GetRotation() * AimYaw * ToWorld.GetRotation().Inverse() * BodyWorld.GetRotation();
	const FVector FrontCenter = BodyWorld.GetLocation() + StanceRotation.RotateVector(BodyWorld.GetScale3D() * FrontRestCenter)
		+ ToWorld.TransformVectorNoScale(BodyPose.GetTranslation());
	const FVector FrontSide = StanceRotation.RotateVector(RestSide).GetSafeNormal();
	const double FrontWidthScale = BodyWorld.TransformVector(RestSide).Size();
	const double MinFrontSide = 0.65 * FrontHalfWidth * FrontWidthScale;
	const double FrontLandingSide = 0.9 * FrontHalfWidth * FrontWidthScale;
	auto FrontSideDistance = [&](const int32 Index, const FVector& Position)
	{
		return FVector::DotProduct(Position - FrontCenter, FrontSide) * (Index == 0 ? 1.0 : -1.0);
	};
	auto ConstrainFrontLanding = [&](const int32 Index, const FVector& Position)
	{
		return Position + FrontSide * (Index == 0 ? 1.0 : -1.0)
			* FMath::Max(0.0, FrontLandingSide - FrontSideDistance(Index, Position));
	};
	// Reposition a threatened planted foot before the body turns over it. Finish any active step first.
	const double ReplantLookAhead = 0.25 * FMath::Max(0.1, FMath::Min(CycleTimeMin, CycleTimeMax));
	const FQuat PredictedTurn(FVector::UpVector, BodyYawRate * ReplantLookAhead);
	const FVector PredictedCenter = Pivot + PredictedTurn.RotateVector(FrontCenter - Pivot) + PlanarVelocity * ReplantLookAhead;
	const FVector PredictedSide = PredictedTurn.RotateVector(FrontSide);
	double FrontReplantRisk[2];
	int32 PriorityFrontFoot = INDEX_NONE;
	double LargestFrontRisk = 0.0;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const double FutureSide = FVector::DotProduct(Feet[Index].PlantWorld - PredictedCenter, PredictedSide) * (Index == 0 ? 1.0 : -1.0);
		FrontReplantRisk[Index] = 0.75 * FrontHalfWidth * FrontWidthScale
			- FMath::Min(FrontSideDistance(Index, Feet[Index].PlantWorld), FutureSide);
		if (!Feet[Index].bSwinging && FrontReplantRisk[Index] > LargestFrontRisk)
		{
			LargestFrontRisk = FrontReplantRisk[Index];
			PriorityFrontFoot = Index;
		}
	}
	DamageActivity = FMath::Lerp(DamageActivity, BrokenLegMask != 0 && bMoving ? 1.0 : 0.0,
		HalfLifeAlpha(DeltaTime, bMoving ? 0.12 : 0.3));
	int32 BrokenFoot = INDEX_NONE;
	for (int32 Index = 0; Index < MuleFootCount; ++Index)
	{
		if ((BrokenLegMask & (1 << Index)) == 0) continue;
		BrokenFoot = Index;
		FMuleGaitFootState& Foot = Feet[Index];
		if (!bMoving && (Foot.bNeedsPlant || Foot.bSwinging) && (Index >= 2 || FrontReplantRisk[Index] <= 0.0))
		{
			// Lower the visible cut end to its ground contact, then keep it planted while idle.
			if (Foot.bSwinging)
				Foot.PlantWorld = ToWorld.TransformPosition(FootTargets[Index].GetLocation());
			const FVector Ground = BodyWorld.TransformPosition(WalkingRestTip(Index));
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
		const FVector Offset = Foot.PlantWorld - BodyWorld.TransformPosition(WalkingRestTip(FootIndex));
		Drift[FootIndex] = Foot.bSwinging || (!bMoving && (BrokenLegMask & (1 << FootIndex)) != 0
			&& (FootIndex >= 2 || FrontReplantRisk[FootIndex] <= 0.0))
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
	const double BaseCycleTime = FMath::Max(
		(EffectiveSpeed > UE_DOUBLE_KINDA_SMALL_NUMBER
			? FMath::Clamp(StrideLength / EffectiveSpeed, MinCycle, MaxCycle)
			: MaxCycle) / Urgency,
		0.5 * MinCycle);
	const double TurnWeight = EffectiveSpeed > UE_DOUBLE_KINDA_SMALL_NUMBER
		? FMath::Clamp(FMath::Abs(BodyYawRate) * FootRadius / EffectiveSpeed, 0.0, 1.0) : 0.0;
	const double FrontScale = FMath::Lerp(1.0, FMath::Clamp(TurnStrideScales.X, 0.1, 2.0), TurnWeight);
	const double RearScale = FMath::Lerp(1.0, FMath::Clamp(TurnStrideScales.Y, 0.1, 2.0), TurnWeight);
	const double Duty = FMath::Clamp(DutyFactor, 0.75, 0.95);
	double CycleTime = FMath::Max(BaseCycleTime * FrontScale, 0.5 * MinCycle);
	if (bMoving || (!bAnySwinging && Drift[MostDriftedFoot] <= IdleStepTolerance && PriorityFrontFoot == INDEX_NONE))
		AttackState.bSettlingJump = false;
	if (AttackState.bSettlingJump) CycleTime = JumpReturnCycle;
	if (bEscaping && bMoving)
	{
		// The outside leg travels farther during a turn. Limit how far the hull can carry a planted leg.
		const double OutsideSpeed = Speed + FMath::Abs(BodyYawRate) * FootRadius;
		const double SupportTravel = FMath::Max(1.0, FMath::Min(MaxFootOffset, 0.45 * StrideLength));
		CycleTime = FMath::Min(CycleTime, FMath::Max(0.5, SupportTravel / (Duty * OutsideSpeed)));
	}
	const double SwingFraction = 1.0 - Duty;
	const double StanceTime = Duty * CycleTime;
	auto PredictLanding = [&](const int32 FootIndex, const double RemainingTime)
	{
		const double Scale = FootIndex < 2 ? FrontScale : RearScale;
		const double SupportTime = bEscaping || FootIndex < 2 ? StanceTime : Duty * BaseCycleTime * RearScale;
		const FVector Tip = WalkingRestTip(FootIndex);
		const FVector Neutral = PredictFoothold(Tip, RemainingTime);
		const FVector Lead = Planar(PredictFoothold(Tip, RemainingTime + 0.5 * SupportTime) - Neutral)
			.GetClampedToMaxSize(0.5 * Duty * StrideLength * Scale
				* ((BrokenLegMask & (1 << FootIndex)) != 0 ? 0.45 : FMath::Lerp(1.0, 0.55, DamageActivity)));
		return Neutral + Lead;
	};
	// The planted rear stance is exactly one idle tolerance ahead of its walking foothold.
	// A rotated world transform can put that distance a few ulps over the boundary.
	const bool bShouldStep = ComboLandingProgress >= 1.0 && (bMoving || bAnySwinging
		|| (!bLoweringAfterHeavyPlant && (PriorityFrontFoot != INDEX_NONE || Drift[MostDriftedFoot] > IdleStepTolerance + UE_KINDA_SMALL_NUMBER)));
	if (!bAnySwinging && PriorityFrontFoot != INDEX_NONE)
	{
		GaitPhase = FootPhaseOffsets[PriorityFrontFoot];
	}
	else if (bShouldStep && !bWasStepping && !bAnySwinging)
	{
		// Resume with the most displaced foot exactly at the start of its swing window.
		GaitPhase = FootPhaseOffsets[bMoving && BrokenFoot != INDEX_NONE ? BrokenFoot : MostDriftedFoot];
	}
	bWasStepping = bShouldStep;
	if (bShouldStep && DeltaTime > 0.0 && !bJumpReturn)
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
			LastLanding.Foot = FootIndex;
			LastLanding.WorldLocation = Foot.PlantWorld;
			++LastLanding.Count;
			DipVelocity -= LandingDipDepth * (bBroken ? 1.4 : 1.0) * ImpulseScale;
			PitchVelocity += (bFootIsFront[FootIndex] ? -1.0 : 1.0)
				* FMath::DegreesToRadians(LandingPitchAngle) * (bBroken ? 1.2 : 1.0) * ImpulseScale;
			if (bBroken) RollVelocity += (bFootIsLeft[FootIndex] ? 1.0 : -1.0)
				* FMath::DegreesToRadians(SwingRollAngle * 0.75) * ImpulseScale;
		}
		else if (!bJumpBracing && !Foot.bSwinging && bInWindow && bShouldStep && (!bBroken || bMoving || FootIndex == PriorityFrontFoot))
		{
			// Idle feet already near rest skip their turn; never start with too little window left.
			const double SettleDistance = AttackState.bSettlingJump ? IdleStepTolerance + UE_KINDA_SMALL_NUMBER : IdleStepTolerance * 0.5;
			const bool bSettled = FootIndex != PriorityFrontFoot && !bMoving && !Foot.bNeedsPlant && Drift[FootIndex] <= SettleDistance;
			// Rear feet need not shuffle every time the shorter front cycle reaches their phase.
			// Keep a planted contact fixed until the next foothold is far enough away; an overstretched
			// foot still replants immediately, and recovery contacts are never delayed.
			const bool bShortRearStep = !bEscaping && FootIndex >= 2 && RearScale > 1.0 && bMoving && !Foot.bNeedsPlant
				&& Drift[FootIndex] < MaxFootOffset
				&& Planar(PredictLanding(FootIndex, (SwingFraction - FootPhase) * CycleTime) - Foot.PlantWorld).Size()
					< 0.75 * EffectiveSpeed * BaseCycleTime * RearScale;
			if (!bSettled && !bShortRearStep && SwingFraction - FootPhase > 0.2 * SwingFraction)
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
				Foot.LandWorld = PredictLanding(FootIndex, RemainingTime);
				const double StepDistance = Planar(Foot.LandWorld - Foot.LiftWorld).Size();
				Foot.StepHeight = Foot.bNeedsPlant ? 0.0 : FMath::Lerp(
					StepHeightMin,
					StepHeightMax,
					FMath::Clamp(StepDistance / FMath::Max(StrideLength, 1.0), 0.0, 1.0)) * (bBroken ? 0.15 : FMath::Lerp(1.0, 0.12, DamageActivity));
				if (AttackState.bSettlingJump)
					Foot.StepHeight = FMath::Min(Foot.StepHeight, 0.28 * StepDistance);
			}
			if (FootIndex < 2)
			{
				// Only the lateral landing coordinate follows the safety corridor during the final descent.
				Foot.LandWorld = ConstrainFrontLanding(FootIndex, Foot.LandWorld);
			}

			// Ease off and onto the sole on a recovery step. The ordinary gait drives into contact.
			const double Vertical = AttackState.bSettlingJump ? FMath::Square(4.0 * S * (1.0 - S)) : SwingVertical(S);
			const double Reach = AttackState.bSettlingJump ? FMath::SmoothStep(LiftEnd * 0.5, 1.0 - LiftEnd * 0.5, S) : SwingHorizontal(S);
			FootWorld = FMath::Lerp(Foot.LiftWorld, Foot.LandWorld, Reach);
			FootWorld.Z += Foot.StepHeight * Vertical;
			if (FootIndex < 2)
			{
				// A foot already inside the corridor lifts out smoothly rather than sliding a planted contact.
				const double StartSide = FMath::Min(MinFrontSide, FrontSideDistance(FootIndex, Foot.LiftWorld));
				const double PathSide = FMath::Lerp(StartSide, MinFrontSide, FMath::SmoothStep(0.0, LiftEnd, S));
				FootWorld += FrontSide * (FootIndex == 0 ? 1.0 : -1.0)
					* FMath::Max(0.0, PathSide - FrontSideDistance(FootIndex, FootWorld));
			}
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

		if (bJumpBracing)
			Foot.JumpContactOffset = GoalWorld.InverseTransformPosition(FootWorld) - RestTips[FootIndex];
		FootTargets[FootIndex] = FTransform(
			GoalDelta.GetRotation(),
			ToWorld.InverseTransformPosition(FootWorld));
	}

	LandedFootIndex = LastLanding.Foot;
	LandedFootLocation = LastLanding.WorldLocation;
	LandingCounter = LastLanding.Count;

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
	const double TiltScale = (BrokenLegMask & 3) == 3 ? 0.7 : 1.0;
	const FQuat Sway = FQuat(Left, PitchAngle * TiltScale) * FQuat(Forward, RollAngle * TiltScale);
	Pelvis.SetRotation((BodyPose.GetRotation() * Sway * Pelvis.GetRotation()).GetNormalized());
	Pelvis.AddToTranslation(Up * DipOffset + BodyPose.GetTranslation());
	Hierarchy->SetGlobalTransform(PelvisKey, Pelvis, false, true);
}
