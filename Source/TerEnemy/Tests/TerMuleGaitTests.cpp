#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/RigUnits/TerMuleHeavyPlant.h"
#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"
#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Misc/AutomationTest.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyController.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleGaitTurnTest, "Ter.SilkTrap.MuleGaitTurning",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

static void PopulateMuleGaitTestHierarchy(URigHierarchy* Hierarchy)
{
	URigHierarchyController* Controller = Hierarchy->GetController(true);
	Controller->AddBone(TEXT("Body_008"), FRigElementKey(), FTransform(FVector(0, 0, 250)));
	static const FName UpperNames[] = {TEXT("Leg_FL_Upper"), TEXT("Leg_FR_Upper"), TEXT("Leg_BL_Upper"), TEXT("Leg_BR_Upper")};
	static const FName StumpNames[] = {TEXT("Leg_FL_Lower08"), TEXT("Leg_FR_Lower08"), TEXT("Leg_BL_Lower08"), TEXT("Leg_BR_Lower08")};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Contact = Ter::MuleRig::GetStumpContactRest(Index);
		Controller->AddBone(UpperNames[Index], FRigElementKey(), FTransform(FVector(Contact.X, Contact.Y * 0.65, 235)));
		Controller->AddBone(StumpNames[Index], FRigElementKey(), FTransform(Contact));
	}
}

bool FTerMuleGaitTurnTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	auto MakeUnit = [&](const int32 BrokenMask)
	{
		FRigUnit_MuleGait Unit;
		Context.SetToWorldSpaceTransform(FTransform::Identity);
		Hierarchy->ResetPoseToInitial();
		Unit.MaxBodySpeed = 0.0;
		Unit.BodyFollowHalfLife = 0.0;
		Unit.BrokenLegMask = BrokenMask;
		Unit.Execute(Context);
		// These cases start planted; the new rear stance may still be settling on the first evaluation.
		for (FMuleGaitFootState& Foot : Unit.Feet)
		{
			Foot.bNeedsPlant = Foot.bSwinging = false;
			Foot.LiftWorld = Foot.LandWorld = Foot.PlantWorld;
		}
		Unit.bWasStepping = false;
		Unit.GaitPhase = 0.0;
		return Unit;
	};
	{
		FRigUnit_MuleGait Unit = MakeUnit(3);
		Unit.Feet[0].PlantWorld.X = -20.0;
		const FVector Planted = Unit.Feet[0].PlantWorld;
		Unit.GaitPhase = 0.5;
		Unit.bWasStepping = true;
		Unit.Execute(Context);
		TestTrue(TEXT("The threatened left front leg steps before the otherwise next right leg"), Unit.Feet[0].bSwinging && !Unit.Feet[1].bSwinging);
		TestTrue(TEXT("A corrective step starts at the planted position instead of sliding the contact"), Unit.Feet[0].LiftWorld.Equals(Planted, 0.001));
	}
	{
		FRigUnit_MuleGait Unit = MakeUnit(3);
		Unit.Feet[0].PlantWorld.X = -20.0;
		Unit.Feet[3].bSwinging = true;
		Unit.Feet[3].LiftWorld = Unit.Feet[3].LandWorld = Unit.Feet[3].PlantWorld;
		Unit.GaitPhase = 0.3;
		Unit.Feet[3].SwingStartPhase = 0.0;
		Unit.bWasStepping = true;
		Unit.Execute(Context);
		TestTrue(TEXT("An active rear step finishes before the front correction begins"), Unit.Feet[3].bSwinging && !Unit.Feet[0].bSwinging);
	}
	{
		FRigUnit_MuleGait Unit = MakeUnit(3);
		Unit.StrideLength = 360.0;
		Unit.MaxFootOffset = 200.0;
		double RearSupportTravel[2] = {};
		int32 RearLifts[2] = {};
		for (int32 Frame = 1; Frame <= 600; ++Frame)
		{
			constexpr double TravelPerFrame = 330.0 / 60.0;
			Context.SetToWorldSpaceTransform(FTransform(FVector(0, Frame * TravelPerFrame, 0)));
			Hierarchy->ResetPoseToInitial();
			Unit.Execute(Context);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (!Unit.Feet[2 + Side].bSwinging)
					RearSupportTravel[Side] += TravelPerFrame;
				else if (RearSupportTravel[Side] > 0.0)
				{
					if (Frame > 120)
					{
						TestTrue(TEXT("A fleeing MULE lifts its rear foot before the hull passes its reach budget"),
							RearSupportTravel[Side] <= Unit.MaxFootOffset);
						++RearLifts[Side];
					}
					RearSupportTravel[Side] = 0.0;
				}
			}
		}
		TestTrue(TEXT("Both rear feet replant throughout the escape"), RearLifts[0] >= 8 && RearLifts[1] >= 8);
	}
	for (const int32 BrokenMask : {0, 3})
	{
		FRigUnit_MuleGait Unit = MakeUnit(BrokenMask);
		bool bOneSwingAtATime = true;
		bool bFrontPathsStayOnTheirOwnSide = true;
		bool bPlantedContactsStayFixed = true;
		for (int32 Frame = 0; Frame < 1200; ++Frame)
		{
			const double Time = Frame / 60.0;
			// Repeated 40 degree/second left/right reversals, with lateral translation and body aim.
			const double Triangle = FMath::Abs(FMath::Fmod(Time * 40.0 + 65.0, 260.0) - 130.0) - 65.0;
			const FTransform ToWorld(FRotator(0, Triangle, 0), FVector(0, 35.0 * FMath::Sin(Time), 0));
			Unit.BodyPresentation = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(20.0 * FMath::Sin(Time * 2.0))));
			Context.SetToWorldSpaceTransform(ToWorld);
			const TArray<FMuleGaitFootState> Before = Unit.Feet;
			Hierarchy->ResetPoseToInitial();
			Unit.Execute(Context);
			int32 Swinging = 0;
			const FQuat Heading = ToWorld.GetRotation() * Unit.BodyPresentation.GetRotation();
			const FVector Side = Heading.RotateVector(FVector::ForwardVector);
			const FVector Center = Unit.BodyWorld.GetLocation();
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Swinging += Unit.Feet[Index].bSwinging ? 1 : 0;
				if (!Before[Index].bSwinging && !Unit.Feet[Index].bSwinging)
					bPlantedContactsStayFixed &= Before[Index].PlantWorld.Equals(Unit.Feet[Index].PlantWorld, 0.001);
				if (Index < 2 && Unit.Feet[Index].bSwinging)
				{
					const FVector Target = ToWorld.TransformPosition(Unit.FootTargets[Index].GetLocation());
					const double SignedSide = FVector::DotProduct(Target - Center, Side) * (Index == 0 ? 1.0 : -1.0);
					// A corrective lift may start inside, but an established swing must not cross the body centre.
					const double FootPhase = FMath::Frac(Unit.GaitPhase - (Index == 0 ? 0.0 : 0.5));
					const double SwingProgress = (FootPhase - Unit.Feet[Index].SwingStartPhase) / (1.0 - Unit.DutyFactor - Unit.Feet[Index].SwingStartPhase);
					if (SwingProgress >= 0.2) bFrontPathsStayOnTheirOwnSide &= SignedSide > 0.0;
				}
			}
			bOneSwingAtATime &= Swinging <= 1;
		}
		TestTrue(FString::Printf(TEXT("Mask %d: reversals retain at least three supporting feet"), BrokenMask), bOneSwingAtATime);
		TestTrue(FString::Printf(TEXT("Mask %d: front swing paths remain on their own side"), BrokenMask), bFrontPathsStayOnTheirOwnSide);
		TestTrue(FString::Printf(TEXT("Mask %d: planted contacts do not slide to enforce separation"), BrokenMask), bPlantedContactsStayFixed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleGaitTurnStrideTest, "Ter.SilkTrap.MuleGaitTurnStride",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleGaitTurnStrideTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	auto MakeUnit = [&](const bool bOriginal)
	{
		FRigUnit_MuleGait Unit;
		Unit.MaxBodySpeed = 195.0;
		Unit.BodyAcceleration = 180.0;
		Unit.MaxTurnRate = 40.0;
		Unit.bFaceMoveDirection = false;
		Unit.StrideLength = 540.0;
		Unit.CycleTimeMin = 0.4;
		Unit.CycleTimeMax = 2.0;
		Unit.MaxFootOffset = 300.0;
		if (bOriginal) Unit.TurnStrideScales = FVector2D(0.7, 1.05);
		return Unit;
	};
	for (const double Direction : {-1.0, 1.0})
	{
		FRigUnit_MuleGait Original = MakeUnit(true), Tuned = MakeUnit(false);
		bool bIdentical = true;
		double Leads[2] = {}, Steps[2] = {};
		int32 Counts[2] = {};
		for (int32 Frame = 0; Frame < 600; ++Frame)
		{
			Context.SetToWorldSpaceTransform(FTransform(FVector(0, Direction * Frame * 2.0, 0)));
			Hierarchy->ResetPoseToInitial(); Original.Execute(Context);
			Hierarchy->ResetPoseToInitial(); Tuned.Execute(Context);
			if (Frame > 240 && Original.bLandedThisFrame)
			{
				const int32 Foot = Original.LandedFootIndex, Pair = Foot / 2;
				Leads[Pair] += Original.BodyWorld.InverseTransformPosition(Original.Feet[Foot].PlantWorld).Y
					- Ter::MuleRig::GetToeTipRest(Foot).Y;
				Steps[Pair] += FVector::Dist2D(Original.Feet[Foot].PlantWorld, Original.Feet[Foot].LiftWorld);
				++Counts[Pair];
			}
			for (int32 Foot = 0; Foot < 4; ++Foot)
				bIdentical &= Original.FootTargets[Foot].Equals(Tuned.FootTargets[Foot], 0.00001)
					&& Original.Feet[Foot].bSwinging == Tuned.Feet[Foot].bSwinging;
		}
		TestTrue(TEXT("Turn-stride tuning leaves straight forward/backward foot targets and timing unchanged"), bIdentical);
		for (int32 Pair = 0; Pair < 2; ++Pair)
		{
			TestTrue(TEXT("Straight walking samples both foot pairs"), Counts[Pair] > 3);
			Leads[Pair] /= FMath::Max(Counts[Pair], 1);
			Steps[Pair] /= FMath::Max(Counts[Pair], 1);
		}
		UE_LOG(LogTemp, Display, TEXT("MULE straight stance dir=%.0f front/rear lead %.1f/%.1f cm, step %.1f/%.1f cm"),
			Direction, Leads[0], Leads[1], Steps[0], Steps[1]);
		TestTrue(TEXT("Rear stance is shifted 25cm backward relative to the shared forward lead"), FMath::IsNearlyEqual(Leads[0] - Leads[1], 25.0, 2.0));
		TestTrue(TEXT("Moving the rear stance backward preserves its straight-walking step length"), FMath::Abs(Steps[0] - Steps[1]) < 2.0);
	}
	for (const double Direction : {-1.0, 1.0})
	{
		double MeanSteps[2][2] = {};
		for (int32 Variant = 0; Variant < 2; ++Variant)
		{
			FRigUnit_MuleGait Unit = MakeUnit(Variant == 0);
			double Distances[2] = {};
			int32 Counts[2] = {};
			for (int32 Frame = 0; Frame < 1800; ++Frame)
			{
				Context.SetToWorldSpaceTransform(FTransform(FRotator(0, Direction * Frame * 40.0 / 60.0, 0)));
				Hierarchy->ResetPoseToInitial(); Unit.Execute(Context);
				if (Frame > 240 && Unit.bLandedThisFrame)
				{
					const int32 Index = Unit.LandedFootIndex;
					Distances[Index / 2] += FVector::Dist2D(Unit.Feet[Index].PlantWorld, Unit.Feet[Index].LiftWorld);
					++Counts[Index / 2];
				}
			}
			for (int32 Pair = 0; Pair < 2; ++Pair)
			{
				TestTrue(TEXT("Both front and rear legs keep stepping during an extended stationary turn"), Counts[Pair] > 5);
				MeanSteps[Variant][Pair] = Distances[Pair] / FMath::Max(Counts[Pair], 1);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("MULE turn stride dir=%.0f front %.1f -> %.1f cm, rear %.1f -> %.1f cm"), Direction,
			MeanSteps[0][0], MeanSteps[1][0], MeanSteps[0][1], MeanSteps[1][1]);
		TestTrue(TEXT("Stationary turning takes shorter front steps"), MeanSteps[1][0] < 0.9 * MeanSteps[0][0]);
		TestTrue(TEXT("Stationary turning takes shorter rear steps"), MeanSteps[1][1] < 0.9 * MeanSteps[0][1]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleStationaryStompGaitTest, "Ter.SilkTrap.MuleStationaryStompGait",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleStationaryStompGaitTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	FRigUnit_MuleGait Unit;
	Unit.MaxBodySpeed = 0.0;
	Unit.BodyFollowHalfLife = 0.0;
	auto Evaluate = [&]()
	{
		Hierarchy->ResetPoseToInitial();
		Unit.Execute(Context);
	};
	Evaluate();
	const FVector RearPlant = Ter::MuleRig::GetToeTipRest(2) + FVector(6, -25, 0);
	const FVector RearSwing = RearPlant + FVector(-8, 3, 35);
	const FVector FrontPlant = Ter::MuleRig::GetToeTipRest(0) + FVector(8, -12, 0);
	Unit.Feet[0].bSwinging = false;
	Unit.Feet[0].PlantWorld = FrontPlant;
	Unit.Feet[2].bSwinging = true;
	Unit.Feet[2].PlantWorld = RearPlant;
	Unit.FootTargets[2].SetLocation(RearSwing);
	Unit.DipOffset = -5.0;
	Unit.RollAngle = FMath::DegreesToRadians(2.0);
	Unit.LeapTuck = 0.0;
	Unit.StompClosure = UE_KINDA_SMALL_NUMBER;
	Evaluate();
	TestTrue(TEXT("Preload starts from the existing front contact and the visible rear swing"),
		Unit.FootTargets[0].GetLocation().Equals(FrontPlant, 0.03) && Unit.FootTargets[2].GetLocation().Equals(RearSwing, 0.001));
	const FRigElementKey PelvisKey(TEXT("Body_008"), ERigElementType::Bone);
	TestTrue(TEXT("The first anticipation frame inherits the dip of the last walking step"),
		FMath::IsNearlyEqual(Hierarchy->GetGlobalTransform(PelvisKey, false).GetLocation().Z, 245.0));
	const FTransform Turn(FQuat(FVector::UpVector, FMath::DegreesToRadians(9.0)));
	Context.SetToWorldSpaceTransform(Turn);
	for (int32 Frame = 0; Frame < 12; ++Frame) Evaluate();
	FVector RearSupport = RearSwing;
	RearSupport.Z = RearPlant.Z;
	TestTrue(TEXT("The rear finishes its step without sliding as the torso aims"),
		Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearSupport, 0.001));
	TestTrue(TEXT("The walking suspension settles before liftoff"), Unit.DipOffset == 0.0 && Unit.RollAngle == 0.0);
	Unit.StompClosure = 1.0;
	Unit.FrontLift = 1.0;
	Evaluate();
	TestTrue(TEXT("A raised front transfers compression to the ground-locked rear ankle"),
		Unit.AnkleCompressions[2] > 0.3 && Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearSupport, 0.001));
	Unit.LeapTuck = -1.0;
	Unit.FrontLift = 0.0;
	for (int32 Frame = 0; Frame < 5; ++Frame) Evaluate();
	TestTrue(TEXT("Both toes absorb impact at the gameplay footprint"),
		Unit.FootTargets[0].GetLocation().Equals(Ter::MuleRig::GetStompToeTip(0), 0.001)
		&& Unit.FootTargets[1].GetLocation().Equals(Ter::MuleRig::GetStompToeTip(1), 0.001)
		&& Unit.AnkleCompressions[0] > 0.8 && Unit.FootFolds[0] > 0.4);
	Unit.StompClosure = 0.75;
	Evaluate();
	TestTrue(TEXT("Right toe opens while left holds the impact point"),
		Unit.FootTargets[1].GetLocation().Z > Ter::MuleRig::GetToeTipRest(1).Z + 30.0
		&& Unit.FootTargets[0].GetLocation().Equals(Ter::MuleRig::GetStompToeTip(0), 0.001));
	Unit.StompClosure = 0.25;
	Evaluate();
	TestTrue(TEXT("Left toe opens after right has planted"),
		Unit.FootTargets[0].GetLocation().Z > Ter::MuleRig::GetToeTipRest(0).Z + 30.0
		&& Unit.FootTargets[1].GetLocation().Equals(Ter::MuleRig::GetToeTipRest(1), 0.001));
	Unit.StompClosure = UE_KINDA_SMALL_NUMBER;
	Evaluate();
	Unit.StompClosure = 0.0;
	Evaluate();
	TestTrue(TEXT("The normal gait resumes from the stomp's rear contact"),
		Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearSupport, 0.001));
	const FTransform SweepEnd(FRotator(0, 30, 0), FVector(640, 0, 0));
	Context.SetToWorldSpaceTransform(SweepEnd);
	Unit.SweepTime = Ter::MuleRig::Sweep::End - 0.01;
	Unit.bReset = true;
	Evaluate();
	Unit.bReset = false;
	Unit.SweepTime = -1.0;
	Unit.Feet[2].PlantWorld += SweepEnd.TransformVector(FVector(0, 0.00001, 0));
	bool bHeldStance = true;
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Evaluate();
		for (int32 Foot = 0; Foot < 4; ++Foot)
			bHeldStance &= Unit.FootTargets[Foot].GetLocation().Equals(Ter::MuleRig::GetToeTipRest(Foot), 0.001);
	}
	TestTrue(TEXT("The completed sweep keeps all four feet planted throughout its idle beat"), bHeldStance);
	Context.SetToWorldSpaceTransform(FTransform::Identity);
	Unit.SweepTime = 1.0 / 60.0;
	Unit.bReset = true;
	Evaluate();
	Unit.bReset = false;
	Unit.SweepTime += 1.0 / 60.0;
	Evaluate();
	for (int32 Foot = 0; Foot < 4; ++Foot)
		TestTrue(TEXT("The next sweep plants at the new origin before lifting a foot"),
			Unit.FootTargets[Foot].GetLocation().Equals(Ter::MuleRig::GetToeTipRest(Foot), 0.001));
	{
		// A body the sweep stance carried forward steps its drifted hind feet after it, one at a time, before the lunge.
		namespace Sweep = Ter::MuleRig::Sweep;
		const FVector HindStance = Unit.Feet[2].LandWorld;
		const FTransform Stepped(FVector(0, 100, 0));
		Context.SetToWorldSpaceTransform(Stepped);
		Unit.SweepTime = Sweep::RaiseLeft;
		Evaluate();
		TestTrue(TEXT("One drifted hind foot steps after the sweep stance"),
			Unit.Feet[2].HindStepTime >= 0.0 && Unit.Feet[3].HindStepTime < 0.0);
		bool bLanded = false;
		for (int32 Frame = 0; Frame < 40 && !bLanded; ++Frame)
		{
			Evaluate();
			bLanded = Unit.bLandedThisFrame && Unit.LandedFootIndex == 2;
		}
		TestTrue(TEXT("The sweep's hind step lands past the stance under the moved body"),
			bLanded && (Unit.Feet[2].LandWorld - HindStance).Equals(FVector(0, 155, 0), 0.01));
		Evaluate();
		TestTrue(TEXT("The other hind foot follows once the first is down"), Unit.Feet[3].HindStepTime >= 0.0);
		for (int32 Frame = 0; Frame < 40 && Unit.Feet[3].HindStepTime >= 0.0; ++Frame) Evaluate();
		Context.SetToWorldSpaceTransform(FTransform(FVector(0, 300, 0)));
		Unit.SweepTime = Sweep::Launch - 0.1;
		Evaluate();
		TestTrue(TEXT("No hind step starts that could not land before the lunge"),
			Unit.Feet[2].HindStepTime < 0.0 && Unit.Feet[3].HindStepTime < 0.0);
	}
	{
		// The combo finisher carries the body forward: the front stance the arms return to moves with it, and the hind
		// foot the finisher is not kicking up steps after it.
		namespace Combo = Ter::MuleRig::ComboStomp;
		Unit.SweepTime = -1.0;
		Unit.ComboStompTime = 1.0 / 60.0;
		Evaluate();
		Unit.ComboStompTime = 0.2;
		Evaluate();
		const FVector FrontTargets[] = {Unit.FootTargets[0].GetLocation(), Unit.FootTargets[1].GetLocation()};
		// The opening strikes step the body while the left arm still stands on its stance: that stance stays planted.
		const FVector LeftStance = FTransform(FVector(0, 300, 0)).TransformPosition(FrontTargets[0]);
		for (const double Time : {0.5, 1.1})
		{
			const FTransform Opening(FVector(0, Time < 1.0 ? 330.0 : 350.0, 0));
			Context.SetToWorldSpaceTransform(Opening);
			Unit.ComboStompTime = Time;
			Evaluate();
			TestTrue(*FString::Printf(TEXT("The left stance stays planted while the opening strikes step (%.1fs)"), Time),
				Opening.TransformPosition(Unit.FootTargets[0].GetLocation()).Equals(LeftStance, 0.01));
		}
		Context.SetToWorldSpaceTransform(FTransform(FVector(0, 400, 0)));
		Unit.ComboStompTime = Combo::ImpactTimes[1] + Combo::WeightTransfer + 0.05;
		Evaluate();
		TestTrue(TEXT("The finisher's hind step waits for the kicked foot and steps the other"),
			Unit.Feet[3].HindStepTime >= 0.0 && Unit.Feet[2].HindStepTime < 0.0);
		TestTrue(TEXT("The front stance the combo returns to follows the stepped body"),
			Unit.FootTargets[0].GetLocation().Equals(FrontTargets[0], 0.01) && Unit.FootTargets[1].GetLocation().Equals(FrontTargets[1], 0.01));
		Unit.ComboStompTime = -1.0;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleJumpLandingTest, "Ter.SilkTrap.MuleJumpLanding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleJumpLandingTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	FRigUnit_MuleGait Unit;
	auto Sample = [&](double Time, int32 Foot)
	{
		Unit.JumpLandingTime = Time;
		Hierarchy->ResetPoseToInitial();
		Unit.Execute(Context);
		return Unit.FootTargets[Foot].GetLocation();
	};
	Unit.LeapTuck = 1.0;
	Unit.BodyPresentation.SetTranslation(FVector::UpVector * FRigUnit_MuleGait::JumpReleaseHeight);
	for (int32 Foot = 0; Foot < 4; ++Foot)
	{
		const FVector Rest = Ter::MuleRig::GetToeTipRest(Foot);
		const FVector Crest = Sample(-1.0, Foot);
		TestTrue(TEXT("At the crest each sole draws inward on its own side with a relaxed ankle"),
			FMath::Abs(Crest.X) < FMath::Abs(Rest.X) && Crest.X * Rest.X > 0.0
			&& Unit.FootFolds[Foot] == 0.0 && Unit.AnkleCompressions[Foot] == 0.0);
	}
	Unit.BodyPresentation = FTransform::Identity;
	for (int32 Foot = 0; Foot < 4; ++Foot)
	{
		TestTrue(TEXT("The extended air pose keeps sole clearance for the final downward stroke"),
			Sample(-1.0, Foot).Z > Ter::MuleRig::GetToeTipRest(Foot).Z + 30.0);
	}
	Unit.LeapTuck = -1.0;
	const int32 Order[] = {0, 3, 1, 2};
	for (int32 Beat = 0; Beat < 4; ++Beat)
	{
		const int32 Foot = Order[Beat];
		const double Contact = Beat / 10.0;
		const FVector Rest = Ter::MuleRig::GetToeTipRest(Foot);
		if (Beat > 0)
		{
			const double Early = Sample(Contact - 0.09, Foot).Z;
			const double Late = Sample(Contact - 0.045, Foot).Z;
			TestTrue(TEXT("The delayed sole settles steadily into contact"),
				FMath::IsNearlyEqual(Early - Late, Late - Rest.Z, 0.01) && Late > Rest.Z + 6.0);
		}
		TestTrue(TEXT("The toe reaches its foothold on its contact beat"), Sample(Contact, Foot).Equals(Rest, 0.01));
		TestTrue(TEXT("The planted toe stays settled"),
			Sample(Contact + 0.045, Foot).Equals(Rest, 0.01) && Unit.AnkleCompressions[Foot] == 0.0);
	}
	// Two feet land outside the idle stance. The other two must remain supports throughout both steps.
	const FName Controls[] = {TEXT("CTRL_Foot_FL"), TEXT("CTRL_Foot_FR"), TEXT("CTRL_Foot_BL"), TEXT("CTRL_Foot_BR")};
	FVector Landed[4];
	FRigControlSettings Settings;
	Settings.ControlType = ERigControlType::Transform;
	for (int32 Foot = 0; Foot < 4; ++Foot)
	{
		Landed[Foot] = Ter::MuleRig::GetToeTipRest(Foot);
		Landed[Foot].Y += Foot == 0 || Foot == 2 ? 110.0 : Foot == 1 ? 18.0 : 0.0;
		Hierarchy->GetController(true)->AddControl(Controls[Foot], FRigElementKey(), Settings,
			FRigControlValue::Make<FTransform>(FTransform(Landed[Foot])));
	}
	int32 LiftedMask = 0;
	bool bKeptSupports = true;
	for (int32 Frame = 0; Frame < 90; ++Frame)
	{
		Unit.bReset = Frame == 0;
		Unit.LeapTuck = Unit.bReset ? FRigUnit_MuleGait::BakedJumpReturn : -1.0;
		Sample(-1.0, 0);
		int32 SwingCount = 0;
		for (int32 Foot = 0; Foot < 4; ++Foot)
		{
			const FVector Tip = Unit.FootTargets[Foot].GetLocation();
			if (Frame == 0 || Foot == 1 || Foot == 3) bKeptSupports &= Tip.Equals(Landed[Foot], 0.01);
			if (Tip.Z > Landed[Foot].Z + 1.0) LiftedMask |= 1 << Foot;
			SwingCount += Unit.Feet[Foot].bSwinging ? 1 : 0;
		}
		bKeptSupports &= SwingCount <= 1;
	}
	TestTrue(TEXT("The baked jump hands off each contact and keeps the close feet planted"), bKeptSupports);
	TestEqual(TEXT("Only feet displaced from idle lift to replant"), LiftedMask, (1 << 0) | (1 << 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleHeavyPlantGaitTest, "Ter.SilkTrap.MuleHeavyPlantGait",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleHeavyPlantGaitTest::RunTest(const FString& Parameters)
{
	using namespace Ter::MuleRig::HeavyPlant;
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	FRigUnit_MuleGait Unit;
	Unit.MaxBodySpeed = Unit.BodyFollowHalfLife = 0.0;
	auto Sample = [&](double Time)
	{
		Unit.StompClosure = Time < 0.0 ? 0.0 : -1.0 - LegPoseTime(Time);
		Unit.BodyPresentation = Time < 0.0 ? FTransform::Identity : BodyPose(Time);
		Hierarchy->ResetPoseToInitial();
		Unit.Execute(Context);
	};
	Sample(-1.0);
	const FVector RearGround = Ter::MuleRig::GetToeTipRest(2) + FVector(6, -25, 0);
	const FVector RearSwing = RearGround + FVector(0, 0, 40);
	Unit.Feet[2].PlantWorld = RearGround;
	Unit.Feet[2].bSwinging = true;
	Unit.FootTargets[2].SetLocation(RearSwing);
	Sample(0.0);
	TestTrue(TEXT("The brace catches the visible walking foot"), Unit.FootTargets[2].GetLocation().Equals(RearSwing, 0.001));
	const FTransform Turn(FQuat(FVector::UpVector, FMath::DegreesToRadians(8.0)));
	Context.SetToWorldSpaceTransform(Turn);
	auto PitchDegrees = [](double Time)
	{
		const FVector Nose = Ter::MuleRig::HeavyPlant::BodyPose(Time).GetRotation().RotateVector(FVector::RightVector);
		return FMath::RadiansToDegrees(FMath::Atan2(Nose.Z, Nose.Y));
	};
	const double PushSpeed = (PitchDegrees(ToeOff) - PitchDegrees(ToeOff - 0.001)) / 0.001;
	const double CoastSpeed = (PitchDegrees(ToeOff + 0.001) - PitchDegrees(ToeOff)) / 0.001;
	TestTrue(TEXT("Planted forelegs accelerate the chest and carry that momentum through release"),
		PitchDegrees(ToeOff) > 30.0 && PushSpeed > 100.0 && FMath::IsNearlyEqual(PushSpeed, CoastSpeed, 3.0));
	TestTrue(TEXT("The chassis passes through a sixty degree apex without hovering"),
		FMath::IsNearlyEqual(PitchDegrees(Apex), 60.0, 0.1)
		&& PitchDegrees(Apex - 0.05) < 59.5 && PitchDegrees(Apex + 0.05) < 59.5);
	auto Height = [](double Time) { return BodyPose(Time).GetTranslation().Z; };
	const double FastRelease = Loaded + 0.5 * (ToeOff - Loaded);
	double PreviousForward = BodyPose(0.0).GetTranslation().Y;
	for (double Time = 0.01; LegPoseTime(Time) <= Release + 0.035; Time += 0.01)
	{
		const double Forward = BodyPose(Time).GetTranslation().Y;
		TestTrue(TEXT("The chassis moves over its planted forefeet from the first crouch through the push"), Forward >= PreviousForward);
		PreviousForward = Forward;
	}
	TestTrue(TEXT("The body visibly shifts ahead of its entry stance before toe-off"), PreviousForward > 80.0);
	TestTrue(TEXT("The braced chassis moves forward and completes the same drive in half the time"),
		FMath::IsNearlyEqual(MotionTime(FastRelease), ToeOff, 0.00001)
		&& FMath::IsNearlyEqual(Height(MotionTime(Loaded + 0.06)), Height(Loaded + 0.12), 0.001)
		&& BodyPose(ToeOff).GetTranslation().Y > BodyPose(Loaded).GetTranslation().Y + 20.0);
	const double BeforeCrest = MotionTime(ApexPlayback - 0.08);
	const double AfterCrest = MotionTime(ApexPlayback + 0.08);
	TestTrue(TEXT("The chest travels slowly through its full height and returns to strike speed"),
		FMath::IsNearlyEqual(Height(MotionTime(ApexPlayback)), Height(Apex), 0.001)
		&& BeforeCrest < Apex && AfterCrest > Apex
		&& Height(BeforeCrest) > Height(Apex) - 5.0 && Height(AfterCrest) > Height(Apex) - 5.0
		&& FMath::IsNearlyEqual(MotionTime(ApexPlayback + 0.32) - MotionTime(ApexPlayback + 0.30), 0.02, 0.00001));
	auto VerticalSpeed = [&](double Time) { return (Height(Time + 0.001) - Height(Time - 0.001)) / 0.002; };
	const double Takeoff = VerticalSpeed(ToeOff + 0.001);
	const double PlantedDriveSpeed = (Height(0.445) - Height(0.440)) / 0.005;
	TestTrue(TEXT("The faster push develops launch speed against the floor before the forelegs release"),
		LegPoseTime(0.445) < Release && LegPoseTime(0.46) > Release && PlantedDriveSpeed > 0.90 * Takeoff
		&& AnkleLoad(LegPoseTime(0.31), 0) > 0.8 && LegPoseTime(ArmApex) == ArmApex && LegPoseTime(Impact) == Impact);
	TestTrue(TEXT("The final grounded push reaches takeoff speed without a second impulse in the air"),
		Takeoff > VerticalSpeed(ToeOff - 0.06) && FMath::IsNearlyEqual(Takeoff, VerticalSpeed(ToeOff - 0.001), 12.0));
	TestTrue(TEXT("The chassis loses upward speed continuously, turns at the apex and gains speed into contact"),
		Takeoff > VerticalSpeed(Apex - 0.1) && VerticalSpeed(Apex - 0.1) > 0.0
		&& FMath::Abs(VerticalSpeed(Apex)) < 1.0
		&& FMath::IsNearlyEqual(VerticalSpeed(Apex - 0.05), -VerticalSpeed(Apex + 0.05), 1.0)
		&& VerticalSpeed(Impact - 0.002) < VerticalSpeed(Impact - 0.08));
	auto Acceleration = [&](double Time) { return (VerticalSpeed(Time + 0.005) - VerticalSpeed(Time - 0.005)) / 0.01; };
	const double FlightAcceleration = Acceleration(Apex);
	for (double Time = ToeOff + 0.01; Time < Impact - 0.01; Time += 0.02)
	{
		TestTrue(TEXT("Vertical velocity changes at a constant rate throughout flight"),
			FlightAcceleration < 0.0 && FMath::IsNearlyEqual(Acceleration(Time), FlightAcceleration, 0.01));
	}
	const FVector FrontRest = Ter::MuleRig::GetToeTipRest(0);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Rest = Ter::MuleRig::GetToeTipRest(Side);
		const FVector Entry = Rest + FVector(9.0, -12.0, 0.0);
		TestTrue(TEXT("Both soles keep their original ground anchor through the extended push and lift off low"),
			ToeTarget(Side, Release + 0.035, Entry, Rest).Equals(Entry, 0.001)
			&& ToeTarget(Side, Release + 0.06, Entry, Rest).Z > Entry.Z
			&& ToeTarget(Side, Release + 0.06, Entry, Rest).Z < Entry.Z + 30.0);
	}
	auto ArmSpeed = [&](double Time)
	{
		return (ToeTarget(0, Time + 0.001, FrontRest, FrontRest).Z - ToeTarget(0, Time - 0.001, FrontRest, FrontRest).Z) / 0.002;
	};
	const double LateSwing = ArmApex + 0.08;
	TestTrue(TEXT("The arms overtake the falling chassis after their own apex"),
		ArmSpeed(ArmApex) > VerticalSpeed(ArmApex) && ArmSpeed(LateSwing) < VerticalSpeed(LateSwing));
	Sample(ToeOff);
	TestTrue(TEXT("The rear foot settles straight down, and both forefeet hold until release"),
		Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearGround, 0.001)
		&& Turn.TransformPosition(Unit.FootTargets[0].GetLocation()).Equals(Ter::MuleRig::GetToeTipRest(0), 0.01)
		&& Turn.TransformPosition(Unit.FootTargets[1].GetLocation()).Equals(Ter::MuleRig::GetToeTipRest(1), 0.01));
	Sample(Apex);
	const double ChassisRise = Unit.BodyPresentation.GetTranslation().Z;
	const double ToeAtBodyApex = Unit.FootTargets[0].GetLocation().Z;
	Sample(ArmApex);
	const FVector High = Unit.FootTargets[0].GetLocation();
	TestTrue(TEXT("The arms continue rising as the chassis begins coming down"),
		High.Z > ToeAtBodyApex + 40.0 && Unit.BodyPresentation.GetTranslation().Z < ChassisRise - 10.0);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Reach = Unit.FootTargets[Side].GetLocation() - Ter::MuleRig::GetToeTipRest(Side);
		TestTrue(TEXT("Both forearms reach overhead after the chassis has finished extending"),
			ChassisRise > 200.0 && Reach.Z - ChassisRise > 450.0);
		TestTrue(TEXT("The raised forearms reach forward and clear the sides of the chassis"),
			Reach.Y > 65.0 && (Side == 0 ? Reach.X : -Reach.X) > 15.0);
	}
	TestTrue(TEXT("The apex keeps the forearms wide and loads the planted hind suspension"),
		High.X > Ter::MuleRig::GetToeTipRest(0).X && High.Z > Ter::MuleRig::GetToeTipRest(0).Z + 100.0
		&& Unit.AnkleCompressions[2] > 0.5 && Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearGround, 0.001));
	Sample((ArmApex + Impact) * 0.5);
	const double MidHeight = Unit.FootTargets[0].GetLocation().Z;
	TestTrue(TEXT("The forearms are dropping at mid-swing with most of the strike still to come"),
		MidHeight < High.Z && MidHeight > FMath::Lerp(Ter::MuleRig::GetStompToeTip(0).Z, High.Z, 0.8));
	Sample(FMath::Lerp(ArmApex, Impact, 0.6));
	TestTrue(TEXT("The delayed downswing carries the forearms forward before contact"),
		Unit.FootTargets[0].GetLocation().Y > High.Y + 30.0 && Unit.FootTargets[0].GetLocation().Z < MidHeight);
	Sample(FMath::Lerp(ArmApex, Impact, 0.9));
	TestTrue(TEXT("The forearms deliver over thirty percent of their stroke in its final tenth"),
		Unit.FootTargets[0].GetLocation().Z > FMath::Lerp(ImpactTip(0).Z, High.Z, 0.30));
	Sample(Impact);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TestTrue(TEXT("Each toe meets its attack footprint 25 cm ahead of the legacy contact"),
			Unit.FootTargets[Side].GetLocation().Equals(ImpactTip(Side), 0.001)
			&& (ImpactTip(Side) - Ter::MuleRig::GetStompToeTip(Side)).Equals(FVector(0, 25, 0), 0.001));
	}
	Sample(Impact + 0.065);
	TestTrue(TEXT("Front hinges take load while both tips stay down"),
		Unit.AnkleCompressions[0] > 0.8 && Unit.FootFolds[1] > 0.4
		&& Unit.FootTargets[0].GetLocation().Equals(ImpactTip(0), 0.001));
	Sample(End);
	Sample(-1.0);
	TestTrue(TEXT("The released gait inherits the rear support"), Turn.TransformPosition(Unit.FootTargets[2].GetLocation()).Equals(RearGround, 0.001));
	Sample(0.0);
	Sample(ArmApex);
	Sample(-1.0);
	TestTrue(TEXT("Cancelling above ground begins lowering both toes"), Unit.FootTargets[0].GetLocation().Z < High.Z);
	bool bBothLanded = false;
	for (int32 Frame = 0; Frame < 30 && !bBothLanded; ++Frame)
	{
		Sample(-1.0);
		bBothLanded = FMath::IsNearlyEqual(Unit.FootTargets[0].GetLocation().Z, Ter::MuleRig::GetToeTipRest(0).Z, 0.01)
			&& FMath::IsNearlyEqual(Unit.FootTargets[1].GetLocation().Z, Ter::MuleRig::GetToeTipRest(1).Z, 0.01);
	}
	TestTrue(TEXT("Both interrupted forelegs reach the ground before the next idle step"), bBothLanded);
	{
		// A goal that walks forward while the chassis rears steps each drifted hind foot back under the body, one at a time.
		Context.SetToWorldSpaceTransform(FTransform::Identity);
		Sample(0.0);
		const FVector HindStance = Unit.Feet[2].LandWorld;
		const FTransform Walked(FVector(0, 100, 0));
		Context.SetToWorldSpaceTransform(Walked);
		Sample(Apex);
		TestTrue(TEXT("One drifted hind foot lifts while the other keeps the support"),
			Unit.Feet[2].HindStepTime >= 0.0 && Unit.Feet[3].HindStepTime < 0.0);
		bool bLanded = false;
		double Peak = 0.0;
		for (int32 Frame = 0; Frame < 40 && !bLanded; ++Frame)
		{
			Sample(Apex);
			Peak = FMath::Max(Peak, Walked.TransformPosition(Unit.FootTargets[2].GetLocation()).Z - HindStance.Z);
			bLanded = Unit.bLandedThisFrame && Unit.LandedFootIndex == 2;
		}
		// A long stride: past the stance under the moved body, but not so far that the foot steps back.
		const FVector Landed = Walked.TransformPosition(Unit.FootTargets[2].GetLocation()) - HindStance;
		TestTrue(TEXT("The hind step arcs over the floor and strides past the stance under the moved body"), bLanded && Peak > 10.0
			&& FMath::IsNearlyZero(Landed.X, 0.01) && FMath::IsNearlyZero(Landed.Z, 0.01) && Landed.Y > 145.0 && Landed.Y < 170.0);
		Sample(Apex);
		TestTrue(TEXT("The other hind foot follows once the first is down"), Unit.Feet[3].HindStepTime >= 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleGaitRecoveryTest, "Ter.SilkTrap.MuleGaitRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleGaitRecoveryTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	PopulateMuleGaitTestHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	FRigUnit_MuleGait Unit;
	Unit.MaxBodySpeed = 0.0;
	Unit.BodyFollowHalfLife = 0.0;
	Unit.BrokenLegMask = 3;
	Unit.LeapTuck = 0.0;
	Unit.FrontLift = 1.0;
	Unit.Execute(Context);
	Unit.LeapTuck = -1.0;
	Unit.FrontLift = 0.0;
	Unit.DownedTime = 0.0;
	Unit.Execute(Context);
	Unit.DownedTime = 3.0;
	Unit.Execute(Context);
	const FVector LeftContact = Unit.FootTargets[0].GetLocation();
	const FVector RightContact = Unit.FootTargets[1].GetLocation();
	bool bContactsPinned = true;
	for (const double DownedTime : {1.6, 1.2, 0.8, 0.4, 0.0, 0.0})
	{
		Unit.DownedTime = DownedTime;
		Unit.BodyPresentation.SetTranslation(FVector(0, 0, 80.0 * (1.0 - DownedTime / 1.6)));
		Hierarchy->ResetPoseToInitial();
		Unit.Execute(Context);
		bContactsPinned &= Unit.FootTargets[0].GetLocation().Equals(LeftContact, 0.001)
			&& Unit.FootTargets[1].GetLocation().Equals(RightContact, 0.001);
	}
	TestTrue(TEXT("Broken front contacts stay on the ground throughout recovery, including repeated paused evaluations"), bContactsPinned);
	Unit.DownedTime = -1.0;
	Unit.Execute(Context);
	TestTrue(TEXT("Resuming the grounded gait does not lift or replant the recovered front feet"),
		!Unit.Feet[0].bSwinging && !Unit.Feet[1].bSwinging
		&& Unit.FootTargets[0].GetLocation().Equals(LeftContact, 0.001)
		&& Unit.FootTargets[1].GetLocation().Equals(RightContact, 0.001));
	return true;
}

#endif
