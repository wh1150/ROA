#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"
#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyController.h"
#include "UObject/StrongObjectPtr.h"

// The carrier rig adds a steering parent while its mesh retains the imported hierarchy.
// Non-additive ControlRigComponent mapping transfers the resulting global bone transforms.
static void SetupMuleSteeringHierarchy(URigHierarchy* Hierarchy)
{
	for (const TCHAR* Side : {TEXT("FL"), TEXT("FR")})
	{
		const FRigElementKey Mid(FName(*FString::Printf(TEXT("Leg_%s_Mid"), Side)), ERigElementType::Bone);
		const FRigElementKey Steering(FName(*FString::Printf(TEXT("Leg_%s_Steering"), Side)), ERigElementType::Bone);
		Hierarchy->GetController(true)->SetParent(Mid, Steering, true);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleJointAxesTest, "Ter.SilkTrap.MuleJointAxes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleJointAxesTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed"));
	if (!TestNotNull(TEXT("Reviewed MULE skeleton"), Mesh)) return false;
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	URigHierarchyController* Controller = Hierarchy->GetController(true);
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
	{
		const int32 Parent = Ref.GetParentIndex(Index);
		Controller->AddBone(Ref.GetBoneName(Index), Parent != INDEX_NONE
			? FRigElementKey(Ref.GetBoneName(Parent), ERigElementType::Bone) : FRigElementKey(),
			Ref.GetRefBonePose()[Index], false);
	}
	SetupMuleSteeringHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	static const TCHAR* Sides[] = {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")};
	bool bHousingRollExercised = false;
	for (const int32 BrokenMask : {0, 3})
	{
		for (const FVector Offset : {FVector::ZeroVector, FVector(25, -20, 15), FVector(-25, 20, -10)})
		{
			for (const double Support : {0.0, 1.0})
			{
				Hierarchy->ResetPoseToInitial();
				FRigUnit_MuleMechanism Unit;
				Unit.bSolveBody = Unit.bSolveWires = false;
				Unit.bUseLocomotorTargets = Unit.bTargetsAreFootTips = true;
				Unit.BrokenLegMask = BrokenMask;
				Unit.BrokenSupportAlpha = Support;
				Unit.Iterations = 24;
				Unit.Precision = 0.05;
				FTransform* Targets[] = {&Unit.FootTargetFL, &Unit.FootTargetFR, &Unit.FootTargetBL, &Unit.FootTargetBR};
				for (int32 Side = 0; Side < 4; ++Side)
				{
					Targets[Side]->SetLocation(((BrokenMask & (1 << Side)) != 0
						? Ter::MuleRig::GetStumpContactRest(Side) : Ter::MuleRig::GetToeTipRest(Side)) + Offset);
				}
				Unit.Execute(Context);
				TestTrue(TEXT("Required mechanism hierarchy exists"), Unit.bValid);
				TestTrue(FString::Printf(TEXT("Foot error %.3fcm, broken=%d, support=%.0f, offset=%s"),
					Unit.MaxLegError, BrokenMask, Support, *Offset.ToString()), Unit.MaxLegError < 0.1);
				Context.SetDeltaTime(0.0);
				for (FTransform* Target : Targets) Target->AddToTranslation(FVector(1, 0, 0));
				Hierarchy->ResetPoseToInitial();
				Unit.Execute(Context);
				TestTrue(TEXT("Zero-time editor evaluation still follows an edited foot goal"), Unit.MaxLegError < 0.1);
				if (BrokenMask)
				{
					Unit.LooseAnkle.Angle = FMath::DegreesToRadians(15.0);
					Unit.LooseAnkle.Speed = 0.0;
					Hierarchy->ResetPoseToInitial();
					Unit.Execute(Context);
					const int32 Ankle = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Lower08"), ERigElementType::Bone));
					TestTrue(TEXT("Paused contact test exercises a nonzero passive ankle angle"),
						Hierarchy->GetLocalTransformByIndex(Ankle, true).GetRotation().AngularDistance(
							Hierarchy->GetLocalTransformByIndex(Ankle, false).GetRotation()) > FMath::DegreesToRadians(1.0));
				}
				for (int32 Side = 0; Side < 4; ++Side)
				{
					auto Bone = [&](const TCHAR* Part)
					{
						return Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_%s"), Sides[Side], Part)), ERigElementType::Bone));
					};
					const int32 Core[] = {Bone(TEXT("Upper")), Bone(TEXT("Mid")), Bone(TEXT("Lower00"))};
					FQuat PausedPose[3];
					for (int32 Index = 0; Index < 3; ++Index) PausedPose[Index] = Hierarchy->GetLocalTransformByIndex(Core[Index], false).GetRotation();
					Hierarchy->ResetPoseToInitial();
					Unit.Execute(Context);
					for (int32 Index = 0; Index < 3; ++Index)
						TestTrue(TEXT("Re-evaluating the same paused pose does not change the leg fold"),
							PausedPose[Index].AngularDistance(Hierarchy->GetLocalTransformByIndex(Core[Index], false).GetRotation()) < FMath::DegreesToRadians(0.1));
					for (const int32 Element : {Bone(TEXT("Upper")), Bone(TEXT("Lower00"))})
					{
						const FQuat Initial = Hierarchy->GetLocalTransformByIndex(Element, true).GetRotation();
						const FQuat Delta = Initial.Inverse() * Hierarchy->GetLocalTransformByIndex(Element, false).GetRotation();
						const FVector Axis = Element == Bone(TEXT("Upper"))
							? Hierarchy->GetGlobalTransformByIndex(Element, true).GetRotation().UnrotateVector(
								Side < 2 ? Ter::MuleRig::GetFrontShoulderAxisRest(Side) : FVector::XAxisVector)
							: FVector::XAxisVector;
						TestTrue(TEXT("Pelvis and cylinder hinges contain no off-axis swing"),
							FVector::CrossProduct(FVector(Delta.X, Delta.Y, Delta.Z), Axis).Size() < 0.00001);
					}
					const int32 Knee = Bone(TEXT("Lower00"));
					const int32 Mid = Bone(TEXT("Mid"));
					const FTransform InitialMid = Hierarchy->GetGlobalTransformByIndex(Mid, true);
					const FVector Roll = InitialMid.GetRotation().UnrotateVector((Hierarchy->GetGlobalTransformByIndex(Knee, true).GetLocation()
						- InitialMid.GetLocation()).GetSafeNormal());
					const FQuat Delta = Hierarchy->GetLocalTransformByIndex(Mid, true).GetRotation().Inverse()
						* Hierarchy->GetLocalTransformByIndex(Mid, false).GetRotation();
					if (Side < 2)
					{
						const FVector HousingAxis = InitialMid.GetRotation().UnrotateVector(Ter::MuleRig::GetFrontHousingAxisRest(Side));
						TestTrue(TEXT("The front housing rolls on its own bearing without steering swing"),
							FVector::CrossProduct(FVector(Delta.X, Delta.Y, Delta.Z), HousingAxis).Size() < 0.00001);
						const int32 Upper = Bone(TEXT("Upper"));
						const int32 Steering = Bone(TEXT("Steering"));
						const FQuat SteeringDelta = Hierarchy->GetLocalTransformByIndex(Steering, true).GetRotation().Inverse()
							* Hierarchy->GetLocalTransformByIndex(Steering, false).GetRotation();
						const FVector SteeringAxis = Hierarchy->GetGlobalTransformByIndex(Steering, true).GetRotation().UnrotateVector(Ter::MuleRig::GetFrontSteeringAxisRest(Side));
						TestTrue(TEXT("The blue linkage yaws independently on the yellow bearing"),
							FVector::CrossProduct(FVector(SteeringDelta.X, SteeringDelta.Y, SteeringDelta.Z), SteeringAxis).Size() < 0.00001);
						for (const int32 Element : {Upper, Steering, Mid})
						{
							const FVector Pivot = Element == Upper ? Ter::MuleRig::GetFrontShoulderPivotRest(Side)
								: (Element == Steering ? Ter::MuleRig::GetFrontSteeringPivotRest(Side) : Ter::MuleRig::GetFrontHousingPivotRest(Side));
							const int32 Parent = Hierarchy->GetFirstParent(Element);
							const FVector Fixed = Hierarchy->GetGlobalTransformByIndex(Parent, false).TransformPosition(
								Hierarchy->GetGlobalTransformByIndex(Parent, true).InverseTransformPosition(Pivot));
							const FVector Actual = Hierarchy->GetGlobalTransformByIndex(Element, false).TransformPosition(
								Hierarchy->GetGlobalTransformByIndex(Element, true).InverseTransformPosition(Pivot));
							TestTrue(TEXT("The blue and purple bearings stay fixed in their moving parents"), FVector::Dist(Fixed, Actual) < 0.001);
						}
					}
					else TestTrue(TEXT("Steering and neck roll carry the housing without a third rotation axis"),
						FMath::IsNearlyEqual(Delta.RotateVector(Roll).Z, Roll.Z, 0.00001));
					bHousingRollExercised |= (Delta.RotateVector(FVector::ZAxisVector) - FVector::ZAxisVector).SizeSquared() > 0.0001;
					const FVector HousingAxle = Hierarchy->GetGlobalTransformByIndex(Mid, false).TransformVectorNoScale(
						InitialMid.GetRotation().UnrotateVector(Hierarchy->GetGlobalTransformByIndex(Knee, true).TransformVectorNoScale(FVector::XAxisVector)));
					const FVector CylinderAxle = Hierarchy->GetGlobalTransformByIndex(Knee, false).TransformVectorNoScale(FVector::XAxisVector);
					TestTrue(TEXT("Inner cylinder and outer housing retain the same axle while steering and rolling"),
						FVector::CrossProduct(HousingAxle, CylinderAxle).Size() < 0.00001);
				}
				Context.SetDeltaTime(1.0 / 60.0);
			}
		}
	}
	TestTrue(TEXT("Contact cases exercise neck roll without locking it out"), bHousingRollExercised);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleJointContinuityTest, "Ter.SilkTrap.MuleJointContinuity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

static bool MuleLegTravelIsValid(const URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee)
{
	auto Delta = [&](const int32 Bone)
	{
		return Hierarchy->GetLocalTransformByIndex(Bone, true).GetRotation().Inverse()
			* Hierarchy->GetLocalTransformByIndex(Bone, false).GetRotation();
	};
	auto Twist = [](const FQuat& Rotation, const FVector& Axis)
	{
		return FMath::UnwindRadians(2.0 * FMath::Atan2(FVector::DotProduct(FVector(Rotation.X, Rotation.Y, Rotation.Z), Axis), Rotation.W));
	};
	const FName UpperName = Hierarchy->GetKey(Upper).Name;
	const int32 Front = UpperName == FName(TEXT("Leg_FL_Upper")) ? 0 : (UpperName == FName(TEXT("Leg_FR_Upper")) ? 1 : INDEX_NONE);
	const FVector Pitch = Hierarchy->GetGlobalTransformByIndex(Upper, true).GetRotation().UnrotateVector(
		Front != INDEX_NONE ? Ter::MuleRig::GetFrontShoulderAxisRest(Front) : FVector::XAxisVector);
	const double DownwardPitch = FMath::RadiansToDegrees(Twist(Delta(Upper), Pitch)) * (Front != INDEX_NONE ? -1.0 : 1.0);
	const bool bHipWithinTravel = FMath::IsWithinInclusive(DownwardPitch, -85.001, 105.001);
	const FTransform RestMid = Hierarchy->GetGlobalTransformByIndex(Mid, true);
	const FVector Roll = RestMid.GetRotation().UnrotateVector((Hierarchy->GetGlobalTransformByIndex(Knee, true).GetLocation()
		- RestMid.GetLocation()).GetSafeNormal());
	const FQuat MidDelta = Delta(Mid);
	if (Front != INDEX_NONE)
	{
		const FVector Axis = RestMid.GetRotation().UnrotateVector(Ter::MuleRig::GetFrontHousingAxisRest(Front));
		const int32 Steering = Hierarchy->GetFirstParent(Mid);
		const FVector SteeringAxis = Hierarchy->GetGlobalTransformByIndex(Steering, true).GetRotation().UnrotateVector(Ter::MuleRig::GetFrontSteeringAxisRest(Front));
		const FQuat SteeringDelta = Delta(Steering);
		const FQuat KneeDelta = Delta(Knee);
		return bHipWithinTravel
			&& FMath::Abs(FMath::RadiansToDegrees(Twist(SteeringDelta, SteeringAxis))) <= 85.001
			&& FVector::CrossProduct(FVector(SteeringDelta.X, SteeringDelta.Y, SteeringDelta.Z), SteeringAxis).Size() < 0.00001
			&& FMath::Abs(FMath::RadiansToDegrees(Twist(MidDelta, Axis))) <= 45.001
			&& FVector::CrossProduct(FVector(MidDelta.X, MidDelta.Y, MidDelta.Z), Axis).Size() < 0.00001
			&& FMath::Abs(FMath::RadiansToDegrees(Twist(KneeDelta, FVector::XAxisVector))) <= 135.001
			&& KneeDelta.Y * KneeDelta.Y + KneeDelta.Z * KneeDelta.Z < 0.00000001;
	}
	const FVector From(Roll.X, Roll.Y, 0.0);
	const FVector Rotated = MidDelta.RotateVector(Roll);
	const FVector To(Rotated.X, Rotated.Y, 0.0);
	const double Yaw = FMath::Atan2(FVector::CrossProduct(From, To).Z, FVector::DotProduct(From, To));
	const FQuat RollDelta = FQuat(FVector::ZAxisVector, -Yaw) * MidDelta;
	const FQuat KneeDelta = Delta(Knee);
	const bool bValid = bHipWithinTravel
		&& FMath::Abs(FMath::RadiansToDegrees(Yaw)) <= 85.001
		&& FMath::Abs(FMath::RadiansToDegrees(Twist(RollDelta, Roll))) <= 45.001
		&& FMath::Abs(FMath::RadiansToDegrees(Twist(KneeDelta, FVector::XAxisVector))) <= 135.001
		&& KneeDelta.Y * KneeDelta.Y + KneeDelta.Z * KneeDelta.Z < 0.00000001;
	if (!bValid)
		UE_LOG(LogTemp, Display, TEXT("MULE travel violation %s pitch=%.6f yaw=%.6f roll=%.6f bend=%.6f offaxis=%.9f"),
			*Hierarchy->GetKey(Upper).Name.ToString(), FMath::RadiansToDegrees(Twist(Delta(Upper), Pitch)),
			FMath::RadiansToDegrees(Yaw), FMath::RadiansToDegrees(Twist(RollDelta, Roll)),
			FMath::RadiansToDegrees(Twist(KneeDelta, FVector::XAxisVector)), KneeDelta.Y * KneeDelta.Y + KneeDelta.Z * KneeDelta.Z);
	return bValid;
}

bool FTerMuleJointContinuityTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed"));
	if (!TestNotNull(TEXT("Reviewed MULE skeleton"), Mesh)) return false;
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
	{
		const int32 Parent = Ref.GetParentIndex(Index);
		Hierarchy->GetController(true)->AddBone(Ref.GetBoneName(Index), Parent != INDEX_NONE
			? FRigElementKey(Ref.GetBoneName(Parent), ERigElementType::Bone) : FRigElementKey(), Ref.GetRefBonePose()[Index], false);
	}
	SetupMuleSteeringHierarchy(Hierarchy.Get());
	TArray<int32, TInlineAllocator<14>> Joints;
	for (const TCHAR* Side : {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")})
		for (const TCHAR* Part : {TEXT("Upper"), TEXT("Mid"), TEXT("Lower00")})
			Joints.Add(Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_%s"), Side, Part)), ERigElementType::Bone)));
	for (const TCHAR* Side : {TEXT("FL"), TEXT("FR")})
		Joints.Add(Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_Steering"), Side)), ERigElementType::Bone)));
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	constexpr double Step = 1.0 / 60.0;
	Context.SetDeltaTime(Step);
	for (const int32 BrokenMask : {0, 3})
	{
		FRigUnit_MuleGait Gait;
		Gait.MaxBodySpeed = 195.0;
		Gait.BodyAcceleration = 180.0;
		Gait.MaxTurnRate = 40.0;
		Gait.bFaceMoveDirection = false;
		Gait.StrideLength = 540.0;
		Gait.StepHeightMin = 80.0;
		Gait.StepHeightMax = 120.0;
		Gait.CycleTimeMin = 0.4;
		Gait.CycleTimeMax = 2.0;
		Gait.MaxFootOffset = 300.0;
		Gait.BrokenLegMask = BrokenMask;
		FRigUnit_MuleMechanism Unit;
		Unit.bSolveWires = false;
		Unit.bUseLocomotorTargets = Unit.bTargetsAreFootTips = true;
		Unit.BrokenLegMask = BrokenMask;
		Unit.Iterations = 24;
		Unit.Precision = 0.05;
		FVector Position = FVector::ZeroVector;
		FQuat Previous[14];
		double LargestJump = 0.0, TotalError = 0.0;
		bool bTravelValid = true;
		double FootErrors[4] = {};
		int32 Contacts[4];
		FVector ContactOffsets[4];
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const bool bBroken = (BrokenMask & (1 << Side)) != 0;
			const TCHAR* SideName = Side == 0 ? TEXT("FL") : Side == 1 ? TEXT("FR") : Side == 2 ? TEXT("BL") : TEXT("BR");
			Contacts[Side] = Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_%s"), SideName,
				bBroken ? TEXT("Lower08") : TEXT("Lower01"))), ERigElementType::Bone));
			ContactOffsets[Side] = Hierarchy->GetGlobalTransformByIndex(Contacts[Side], true).InverseTransformPosition(
				bBroken ? Ter::MuleRig::GetStumpContactRest(Side) : Ter::MuleRig::GetToeTipRest(Side));
		}
		for (int32 Frame = 0; Frame < 720; ++Frame)
		{
			const double Time = Frame * Step;
			if (BrokenMask)
			{
				const double Limp = FMath::Sin(Time * 2.0 * UE_DOUBLE_PI * 1.15);
				const FQuat Tilt = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(2.8 * Limp))
					* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-5.6));
				Gait.BodyPresentation = FTransform(Tilt, FVector(0, 0, -35.0 - 8.0 * FMath::Max(Limp, 0.0))
					+ Tilt.RotateVector(FVector::UpVector) * 41.0);
			}
			const FQuat Rotation(FRotator(0, 65.0 * FMath::Sin(Time * (40.0 / 65.0)), 0));
			Position += Rotation.RotateVector(FVector::YAxisVector) * 120.0 * Step;
			Context.SetToWorldSpaceTransform(FTransform(Rotation, Position));
			// ControlRigComponent resets input bones every frame; persistent unit state must survive it.
			Hierarchy->ResetPoseToInitial();
			Gait.Execute(Context);
			Unit.FootTargetFL = Gait.FootTargets[0];
			Unit.FootTargetFR = Gait.FootTargets[1];
			Unit.FootTargetBL = Gait.FootTargets[2];
			Unit.FootTargetBR = Gait.FootTargets[3];
			Unit.FootFolds = Gait.FootFolds;
			Unit.AnkleCompressions = Gait.AnkleCompressions;
			Unit.BrokenSupportAlpha = Gait.DamageActivity;
			Unit.Execute(Context);
			for (int32 Side = 0; Side < 4; ++Side)
				bTravelValid &= MuleLegTravelIsValid(Hierarchy.Get(), Joints[Side * 3], Joints[Side * 3 + 1], Joints[Side * 3 + 2]);
			for (int32 Index = 0; Index < Joints.Num(); ++Index)
			{
				const FQuat Current = Hierarchy->GetLocalTransformByIndex(Joints[Index], false).GetRotation();
				if (Frame > 0) LargestJump = FMath::Max(LargestJump, FMath::RadiansToDegrees(Current.AngularDistance(Previous[Index])));
				Previous[Index] = Current;
			}
			double FrameError = 0.0;
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const FVector Actual = Hierarchy->GetGlobalTransformByIndex(Contacts[Side], false).TransformPosition(ContactOffsets[Side]);
				const double Error = FVector::Distance(Actual, Gait.FootTargets[Side].GetLocation());
				FootErrors[Side] += Error;
				FrameError = FMath::Max(FrameError, Error);
			}
			TotalError += FrameError;
		}
		AddInfo(FString::Printf(TEXT("Continuity broken=%d max-step=%.3f mean-max-error=%.3f per-foot=%.3f/%.3f/%.3f/%.3f"),
			BrokenMask, LargestJump, TotalError / 720.0, FootErrors[0] / 720.0, FootErrors[1] / 720.0, FootErrors[2] / 720.0, FootErrors[3] / 720.0));
		TestTrue(FString::Printf(TEXT("Broken=%d: largest joint change %.2f degrees per frame"), BrokenMask, LargestJump), LargestJump < 25.0);
		TestTrue(FString::Printf(TEXT("Broken=%d: mean maximum contact error %.3fcm (feet %.3f/%.3f/%.3f/%.3f)"), BrokenMask,
			TotalError / 720.0, FootErrors[0] / 720.0, FootErrors[1] / 720.0, FootErrors[2] / 720.0, FootErrors[3] / 720.0), TotalError / 720.0 < 2.0);
		TestTrue(TEXT("Every leg remains within its mechanical travel throughout walking"), bTravelValid);
	}
	// Captured from the user's paused PIE: BR pitch had drifted to 113 degrees at a nearly rest foothold.
	Hierarchy->ResetPoseToInitial();
	Context.SetToWorldSpaceTransform(FTransform::Identity);
	FRigUnit_MuleMechanism Recovery;
	Recovery.bSolveBody = Recovery.bSolveWires = false;
	Recovery.bUseLocomotorTargets = Recovery.bTargetsAreFootTips = true;
	Recovery.Iterations = 24;
	Recovery.Precision = 0.05;
	FTransform* Targets[] = {&Recovery.FootTargetFL, &Recovery.FootTargetFR, &Recovery.FootTargetBL, &Recovery.FootTargetBR};
	for (int32 Side = 0; Side < 4; ++Side) Targets[Side]->SetLocation(Ter::MuleRig::GetToeTipRest(Side));
	Recovery.Execute(Context);
	FTerMuleLegPoseState& BadPose = Recovery.LegPoses[3];
	BadPose.UpperRotation = FQuat(0.4474531253, 0.8843315730, -0.0040203679, -0.1331435551);
	BadPose.MidRotation = FQuat(0.0664897173, -0.0324793741, -0.0170495933, 0.9971125910);
	BadPose.KneeRotation = FQuat(-0.5650414860, 0.2750280277, 0.7777009914, -0.0163972896);
	bool bRecoveredTravel = true;
	for (int32 Frame = 0; Frame < 180; ++Frame)
	{
		Hierarchy->ResetPoseToInitial();
		Recovery.Execute(Context);
		bRecoveredTravel &= MuleLegTravelIsValid(Hierarchy.Get(), Joints[9], Joints[10], Joints[11]);
	}
	TestTrue(TEXT("The captured inverted BR pose returns to legal mechanical travel"), bRecoveredTravel);
	TestTrue(FString::Printf(TEXT("Recovering the captured pose retains its ground contact (%.3fcm)"), Recovery.MaxLegError), Recovery.MaxLegError < 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleBulldozerPoseTest, "Ter.SilkTrap.MuleBulldozerPose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleBulldozerPoseTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed"));
	if (!TestNotNull(TEXT("Reviewed mesh with separate steering links"), Mesh)) return false;
	TStrongObjectPtr<URigHierarchy> Hierarchy(NewObject<URigHierarchy>());
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
	{
		const int32 Parent = Ref.GetParentIndex(Index);
		Hierarchy->GetController(true)->AddBone(Ref.GetBoneName(Index), Parent != INDEX_NONE
			? FRigElementKey(Ref.GetBoneName(Parent), ERigElementType::Bone) : FRigElementKey(), Ref.GetRefBonePose()[Index], false);
	}
	static const FName ContactControls[] = {TEXT("CTRL_Foot_FL"), TEXT("CTRL_Foot_FR"), TEXT("CTRL_Foot_BL"), TEXT("CTRL_Foot_BR")};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FRigControlSettings Settings;
		Settings.ControlType = ERigControlType::Transform;
		Hierarchy->GetController(true)->AddControl(ContactControls[Index], FRigElementKey(), Settings,
			FRigControlValue::Make<FTransform>(FTransform(Ter::MuleRig::GetToeTipRest(Index))));
	}
	SetupMuleSteeringHierarchy(Hierarchy.Get());
	FControlRigExecuteContext Context;
	Context.Hierarchy = Hierarchy.Get();
	Context.SetDeltaTime(1.0 / 60.0);
	FRigUnit_MuleGait Gait;
	FRigUnit_MuleBulldozer Attack;
	FRigUnit_MuleMechanism Mechanism;
	Mechanism.bSolveBody = Mechanism.bSolveWires = false;
	Mechanism.bUseLocomotorTargets = Mechanism.bTargetsAreFootTips = true;
	Mechanism.Iterations = 24;
	Mechanism.Precision = 0.05;
	double ContactError = 0.0, Across = 0.0, Vertical = 0.0;
	double SideAcross[2] = {};
	int32 Samples = 0;
	auto ReboundHeight = [](const double T) { return Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T)).GetLocation().Z; };
	TestTrue(TEXT("The gathered bar reaches its apex before entering the accelerating descent"),
		ReboundHeight(0.5) < ReboundHeight(0.57) && ReboundHeight(0.57) > ReboundHeight(0.65));
	constexpr double Release = 1.0 / 3.0, Epsilon = 0.00001;
	const double PushSpeed = (ReboundHeight(Release) - ReboundHeight(Release - Epsilon)) / Epsilon;
	const double LaunchSpeed = (ReboundHeight(Release + Epsilon) - ReboundHeight(Release)) / Epsilon;
	TestTrue(TEXT("The planted push and airborne launch have continuous upward speed"), FMath::Abs(PushSpeed - LaunchSpeed) < 0.2);
	auto Acceleration = [&](const double T) { return (ReboundHeight(T + 0.01) - 2.0 * ReboundHeight(T) + ReboundHeight(T - 0.01)) / 0.0001; };
	for (const double T : {0.4, 0.5, 0.62, 0.8, 0.95})
		TestTrue(TEXT("The complete airborne arc has the same downward acceleration before and after its apex"),
			Acceleration(T) < 0.0 && FMath::IsNearlyEqual(Acceleration(T), Acceleration(0.7), 0.0001));
	for (double T = 0.0; T <= 1.0; T += 0.01)
		TestTrue(TEXT("Delaying front-foot release never retimes the body trajectory"),
			Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T, 1.0 / 3.0)).Equals(
				Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T, 2.0 / 3.0))));
	const FTransform ImpactRest = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, -1));
	TestTrue(TEXT("The chest rises early before locking into the slam pose"),
		Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(0.38)).GetRotation().RotateVector(FVector::YAxisVector).Z
		> Ter::MuleRig::GetBulldozerPreparationBody(1.0).GetRotation().RotateVector(FVector::YAxisVector).Z);
	TestTrue(TEXT("Impact rebounds once as a locked heavy object and settles into the authored pose"),
		Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(0.25 / 1.3)).GetLocation().Z > ImpactRest.GetLocation().Z + 9.0
		&& Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(0.5 / 1.3)).Equals(ImpactRest));
	int32 ImpactPeaks = 0;
	double PreviousHeight = 0.0, PreviousSlope = -1.0;
	for (int32 Index = 1; Index < 100; ++Index)
	{
		const double Height = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(Index * 0.005 / 1.3)).GetLocation().Z - ImpactRest.GetLocation().Z;
		const double Slope = Height - PreviousHeight;
		if (Slope < 0.0 && PreviousSlope >= 0.0) ++ImpactPeaks;
		PreviousSlope = Slope;
		PreviousHeight = Height;
	}
	TestEqual(TEXT("Landing has exactly one rebound peak, without chatter"), ImpactPeaks, 1);
	const FTransform SlideRest = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 1));
	const FQuat SlideRotation = FQuat(-0.029957682, -0.005684827, 0.011959593, 0.999463558).GetNormalized();
	TestTrue(TEXT("The slide finishes in the user's prone Blender body pose"), SlideRest.GetRotation().AngularDistance(SlideRotation) < 0.000001);
	TestTrue(TEXT("One launch begins from the unchanged slam and lands into a low slide"),
		Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 0)).Equals(ImpactRest)
		&& SlideRest.GetLocation().Z < ImpactRest.GetLocation().Z
		&& Ter::MuleRig::GetBulldozerSlideWeight(0.55) == 1.0);
	TestTrue(TEXT("The grounded slide carries drag vibration after its landing"), !Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 0.70)).Equals(SlideRest));
	TestTrue(TEXT("A single impulse covers most distance early and decelerates into the slide"),
		Ter::MuleRig::GetBulldozerDashDistanceAlpha(0) == 0 && Ter::MuleRig::GetBulldozerDashDistanceAlpha(1) == 1
		&& Ter::MuleRig::GetBulldozerDashDistanceAlpha(0.5) > 0.5 && Ter::MuleRig::GetBulldozerDashDistanceAlpha(0.1) < 0.1);
	const FTransform RightSupport = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerRecoveryPose(Ter::MuleRig::RightPlant));
	const FTransform LeftSupport = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerRecoveryPose(0.6));
	const FVector LeftPivot = Ter::MuleRig::GetFrontShoulderPivotRest(0) - FVector(0, -78.300017, 326.685997);
	TestTrue(TEXT("The left shoulder stays fixed until the right foot bears weight"),
		RightSupport.TransformPosition(LeftPivot).Equals(SlideRest.TransformPosition(LeftPivot), 0.001));
	TestTrue(TEXT("The left step returns the torso upright without leaning to the opposite side"), LeftSupport.GetRotation().Y >= 0.0 && LeftSupport.GetRotation().Y < RightSupport.GetRotation().Y);
	const FVector RecoveryPelvis(0, -78.300017, 326.685997);
	const FVector RightHip = Ter::MuleRig::GetFrontShoulderPivotRest(1);
	const FVector HipStart = RecoveryPelvis + RightSupport.TransformPosition(RightHip - RecoveryPelvis);
	const FTransform HipRise = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerRecoveryPose((1.0 + Ter::MuleRig::LeftRelease) * 0.5));
	TestTrue(TEXT("The standing rotation pivots at the extending right hip"), FVector::Distance(RecoveryPelvis + HipRise.TransformPosition(RightHip - RecoveryPelvis), FMath::Lerp(HipStart, RightHip, 0.5)) < 0.001);
	for (double T : {0.5, 0.65, 0.85, 1.0})
	{
		const FTransform Falling = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T));
		TestTrue(TEXT("The gathered chassis keeps its impact orientation throughout the drop"),
			Falling.GetRotation().AngularDistance(ImpactRest.GetRotation()) < 0.00001);
	}
	for (int32 SampleFrame = 0; SampleFrame < 682; ++SampleFrame)
	{
		const int32 Frame = SampleFrame % 341;
		FVector AttackPose(0, 0, -1);
		FTransform Body;
		if (Frame < 36) Body = Ter::MuleRig::GetBulldozerPreparationBody(Frame / 35.0);
		else if (Frame < 91)
		{
			AttackPose = Ter::MuleRig::GetBulldozerReboundPose((Frame - 36) / 54.0, 0.0);
			Body = Ter::MuleRig::GetBulldozerBodyPose(AttackPose);
		}
		else
		{
			const double Blend = Frame < 281 ? 1.0 : 0.0;
			const double Dash = Frame >= 116 && Frame < 149 ? (Frame - 116) / 32.0 : -1.0;
			AttackPose = FVector(Blend, 0, Dash);
			if (Frame < 116) AttackPose = Ter::MuleRig::GetBulldozerImpactPose((Frame - 90) / 60.0);
			if (Frame >= 149 && Frame <= 280) AttackPose = Ter::MuleRig::GetBulldozerRecoveryPose((Frame - 149) / 131.0);
			Body = Ter::MuleRig::GetBulldozerBodyPose(AttackPose);
		}
		const double Distance = (SampleFrame / 341) * (650.0 + Ter::MuleRig::BulldozerSlamTravel)
			+ Ter::MuleRig::GetBulldozerSlamTravel((Frame - 36) / 54.0)
			+ (Frame < 116 ? 0.0 : Ter::MuleRig::GetBulldozerDashDistanceAlpha((Frame - 116) / 32.0) * 650.0);
		Context.SetToWorldSpaceTransform(FTransform(FVector(0, Distance, 0)));
		FTransform PreviousContacts[4];
		for (int32 Index = 0; Index < 4; ++Index) PreviousContacts[Index] = Hierarchy->GetGlobalTransform(FRigElementKey(ContactControls[Index], ERigElementType::Control), false);
		Hierarchy->ResetPoseToInitial();
		for (int32 Index = 0; Index < 4; ++Index) Hierarchy->SetGlobalTransform(FRigElementKey(ContactControls[Index], ERigElementType::Control), PreviousContacts[Index], false, true);
		Gait.bReset = Frame < 281;
		Gait.BodyPresentation = Body;
		Gait.Execute(Context);
		const FRigElementKey BodyKey(TEXT("Body_008"), ERigElementType::Bone);
		if (Frame >= 36 && Frame <= 90)
		{
			FTransform WalkingBody = Hierarchy->GetGlobalTransform(BodyKey, false);
			WalkingBody.AddToTranslation(FVector(0, 0, 3));
			Hierarchy->SetGlobalTransform(BodyKey, WalkingBody, false, true);
		}
		Attack.Pose = AttackPose;
		Attack.BodyPresentation = Gait.BodyPresentation;
		Attack.WalkingTargets = Gait.FootTargets;
		Attack.Execute(Context);
		if (Frame >= 134 && Frame <= 148)
			TestTrue(TEXT("Both hind legs keep the authored slide instead of cycling through walking steps"), Attack.RearSlideWeight == 1.0);
		if (Frame >= 36 && Frame <= 90)
			TestTrue(TEXT("Walking body spring cannot change the attack's planted push or ballistic height"),
				FMath::IsNearlyEqual(Hierarchy->GetGlobalTransform(BodyKey, false).GetLocation().Z,
					Hierarchy->GetGlobalTransform(BodyKey, true).GetLocation().Z + Body.GetLocation().Z, 0.001));
		Mechanism.FrontBarPose = Attack.FrontBarWeight;
		Mechanism.FrontBarLiftPose = Attack.FrontLiftWeight;
		Mechanism.FrontRecoveryProgress = Attack.RecoveryProgress;
		Mechanism.RearSlidePose = Attack.RearSlideWeight;
		Mechanism.FootTargetFL = Attack.FootTargets[0];
		Mechanism.FootTargetFR = Attack.FootTargets[1];
		Mechanism.FootTargetBL = Attack.FootTargets[2];
		Mechanism.FootTargetBR = Attack.FootTargets[3];
		Mechanism.FootFolds = Gait.FootFolds;
		Mechanism.Execute(Context);
		if (Frame == 148)
			for (int32 Rear = 0; Rear < 2; ++Rear)
			{
				const FRigElementKey Knee(Rear == 0 ? TEXT("Leg_BL_Lower00") : TEXT("Leg_BR_Lower00"), ERigElementType::Bone);
				const FVector Expected = Rear == 0 ? FVector(112.454788, -275.149353, 76.088547) : FVector(-117.824722, -275.250854, 92.501389);
				TestTrue(FString::Printf(TEXT("The trailing rear leg matches Blender (frame %d side %d, %s)"), SampleFrame, Rear, *Hierarchy->GetGlobalTransform(Knee, false).GetLocation().ToString()), FVector::Distance(Hierarchy->GetGlobalTransform(Knee, false).GetLocation(), Expected) < 0.1);
			}
		if (Frame >= 91 && Frame < 149)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				static const FName Toes[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Toes[Side], ERigElementType::Bone));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				const FVector Tip = Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip);
				TestTrue(FString::Printf(TEXT("The arm follows its attack contact (frame %d side %d, %.2fcm)"), SampleFrame, Side, FVector::Distance(Tip, Attack.FootTargets[Side].GetLocation())),
					FVector::Distance(Tip, Attack.FootTargets[Side].GetLocation()) < (Side < 2 ? 2.0 : 10.0));
			}
		if (Frame == 20 || Frame == 35)
		{
			TestTrue(TEXT("The arms remain planted throughout loading before the rising gather"),
				Attack.FrontBarWeight == 0.0 && Attack.FootTargets[0].Equals(Gait.FootTargets[0]) && Attack.FootTargets[1].Equals(Gait.FootTargets[1]) && Mechanism.MaxLegError < 2.0);
		}
		if (Frame >= 45 && Frame < 90)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Mid = Hierarchy->GetIndex(FRigElementKey(Side == 0 ? TEXT("Leg_FL_Mid") : TEXT("Leg_FR_Mid"), ERigElementType::Bone));
				const FQuat Initial = Hierarchy->GetLocalTransformByIndex(Mid, true).GetRotation();
				const FVector Axis = Hierarchy->GetGlobalTransformByIndex(Mid, true).GetRotation().UnrotateVector(Ter::MuleRig::GetFrontHousingAxisRest(Side));
				const double Expected = FMath::Lerp(Mechanism.LegPoses[Side].ReturnAngles[2], Ter::MuleRig::GetBulldozerJointAngles(Side)[2], Attack.FrontBarWeight);
				TestTrue(FString::Printf(TEXT("Closure follows its inward hinges (frame %d side %d, start %.3f weight %.3f)"), SampleFrame, Side, Mechanism.LegPoses[Side].ReturnAngles[2], Attack.FrontBarWeight),
					(Initial * FQuat(Axis, Expected)).AngularDistance(Hierarchy->GetLocalTransformByIndex(Mid, false).GetRotation()) < FMath::DegreesToRadians(0.1));
			}
		if (Frame >= 45 && Frame <= 49)
		{
			TestTrue(TEXT("The legs lift before they begin gathering inward"), Attack.FrontBarWeight < 0.000001 && Attack.FrontLiftWeight > 0.0);
			for (int32 Side = 0; Side < 2; ++Side)
				TestTrue(TEXT("The upward tuck retains the planted steering and housing bearings"),
					FMath::IsNearlyEqual(Mechanism.LegPoses[Side].LiftAngles[1], Mechanism.LegPoses[Side].ReturnAngles[1], 0.000001)
					&& FMath::IsNearlyEqual(Mechanism.LegPoses[Side].LiftAngles[2], Mechanism.LegPoses[Side].ReturnAngles[2], 0.000001));
		}
		if (Frame >= 45 && Frame <= 90)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				static const FName Toes[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Toes[Side], ERigElementType::Bone));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				const double Clearance = Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip).Z - Gait.FootTargets[Side].GetLocation().Z;
				TestTrue(FString::Printf(TEXT("Neither foot penetrates its planted plane while lifting and gathering (frame %d side %d, %.3fcm)"), SampleFrame, Side, Clearance), Clearance >= -0.1);
			}
		if (Frame == 49)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				static const FName Toes[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Toes[Side], ERigElementType::Bone));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				TestTrue(FString::Printf(TEXT("Both feet tuck upward before gathering (frame %d side %d)"), SampleFrame, Side),
					Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip).Z > Gait.FootTargets[Side].GetLocation().Z + 10.0);
			}
		if (Frame >= 63 && Frame <= 90)
		{
			TestTrue(TEXT("The bar is already closed before the apex and remains fixed throughout descent"), Attack.FrontBarWeight == 1.0 && Attack.FrontLiftWeight == 0.0);
			if (Frame == 63) TestTrue(TEXT("Both arms close while the chassis is still rising"), ReboundHeight(0.51) > ReboundHeight(0.5));
		}
		if (Frame >= 113 && Frame < 116)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TCHAR* Prefix = Side == 0 ? TEXT("FL") : TEXT("FR");
				auto Bone = [&](const TCHAR* Part) { return Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_%s"), Prefix, Part)), ERigElementType::Bone)); };
				const FVector Direction = (Hierarchy->GetGlobalTransformByIndex(Bone(TEXT("Lower08")), false).GetLocation()
					- Hierarchy->GetGlobalTransformByIndex(Bone(TEXT("Lower00")), false).GetLocation()).GetSafeNormal();
				Across += Direction.X * (Side == 0 ? -1.0 : 1.0);
				SideAcross[Side] += Direction.X * (Side == 0 ? -1.0 : 1.0);
				Vertical += FMath::Abs(Direction.Z);
				ContactError += Mechanism.MaxLegError;
				++Samples;
			}
		}
		if (Frame == 114)
		{
			const int32 Knee = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FL_Lower00"), ERigElementType::Bone));
			const FVector LeftTip = Ter::MuleRig::GetBulldozerToeTip(0);
			const FQuat Lift((Ter::MuleRig::GetBulldozerToeTip(1) - LeftTip).GetSafeNormal(), FMath::DegreesToRadians(25.0));
			const auto PlantedElbow = [&](const FVector& Captured) { return LeftTip + Lift.RotateVector(Captured - LeftTip); };
			TestTrue(TEXT("The planted arm keeps the captured elbow angle on the lifted chassis"),
				FVector::Distance(Hierarchy->GetGlobalTransformByIndex(Knee, false).GetLocation(), PlantedElbow(FVector(169.048309, 91.402374, 82.449665))) < 0.1);
			const int32 RightKnee = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Lower00"), ERigElementType::Bone));
			TestTrue(FString::Printf(TEXT("The right arm preserves the user's asymmetric Blender pose: %s"), *Hierarchy->GetGlobalTransformByIndex(RightKnee, false).GetLocation().ToString()),
				FVector::Distance(Hierarchy->GetGlobalTransformByIndex(RightKnee, false).GetLocation(), PlantedElbow(FVector(-153.891922, 101.280876, 112.597854))) < 0.1);
		}
		if (Frame >= 149 && Frame <= 280)
			for (int32 Side = 0; Side < 4; ++Side)
			{
				static const FName Toes[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Toes[Side], ERigElementType::Bone));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				const FVector Tip = Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip);
				const double RecoveryStep = Side < 2 ? Ter::MuleRig::GetBulldozerRecoveryStep(Side, Attack.RecoveryProgress) : Attack.RecoveryProgress >= (Side == 2 ? Ter::MuleRig::RightPlant : 0.90) ? 1.0 : 0.0;
				TestTrue(FString::Printf(TEXT("The recovery swing stays above the floor (frame %d side %d, %.2fcm)"), Frame, Side, Tip.Z), Tip.Z >= (Side < 2 ? 0.0 : -1.0));
				if (RecoveryStep >= 1.0)
					TestTrue(FString::Printf(TEXT("The supporting foot stays planted through the right-hip rise (frame %d side %d, %.2fcm)"), Frame, Side, FVector::Distance(Tip, Attack.FootTargets[Side].GetLocation())),
						FVector::Distance(Tip, Attack.FootTargets[Side].GetLocation()) < (Side < 2 ? 2.0 : 10.0));
			}
		if (Frame == 281)
			for (int32 Side = 0; Side < 2; ++Side)
				TestTrue(TEXT("Walking inherits the recovery footholds without snapping outward"), FVector::Dist2D(Gait.FootTargets[Side].GetLocation(), Ter::MuleRig::GetBulldozerRecoveryContact(Side)) < 0.1);
		if (Frame == 340)
			for (const TCHAR* Prefix : {TEXT("FL"), TEXT("FR")})
			{
				auto Bone = [&](const TCHAR* Part) { return Hierarchy->GetIndex(FRigElementKey(FName(*FString::Printf(TEXT("Leg_%s_%s"), Prefix, Part)), ERigElementType::Bone)); };
				const int32 Side = FCString::Strcmp(Prefix, TEXT("FL")) == 0 ? 0 : 1;
				const int32 Toe = Bone(TEXT("Lower01"));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				const double RecoveryError = FVector::Distance(Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip), Gait.FootTargets[Side].GetLocation());
				TestTrue(FString::Printf(TEXT("%s returns to its walking contact after the attack (%.2fcm)"), Prefix, RecoveryError), RecoveryError < 2.0);
				TestTrue(TEXT("Attack recovery returns to ordinary joint travel without an inverted fold"),
					MuleLegTravelIsValid(Hierarchy.Get(), Bone(TEXT("Upper")), Bone(TEXT("Mid")), Bone(TEXT("Lower00"))));
			}
	}
	AddInfo(FString::Printf(TEXT("Bulldozer bar across=%.3f vertical=%.3f contact=%.3fcm"), Across / Samples, Vertical / Samples, ContactError / Samples));
	TestTrue(FString::Printf(TEXT("The closed front bar reaches sideways across the body (FL %.3f FR %.3f, vertical %.3f, contact %.3fcm)"), SideAcross[0] * 2 / Samples, SideAcross[1] * 2 / Samples, Vertical / Samples, ContactError / Samples), Across / Samples > 0.8);
	TestTrue(TEXT("The closed front bar stays close to horizontal"), Vertical / Samples < 0.3);
	TestTrue(FString::Printf(TEXT("The attack matches its authored contacts (%.3fcm)"), ContactError / Samples), ContactError / Samples < 2.0);
	return true;
}

#endif
