#if WITH_DEV_AUTOMATION_TESTS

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
