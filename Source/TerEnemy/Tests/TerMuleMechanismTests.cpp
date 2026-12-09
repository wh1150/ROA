#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"
#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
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
	const FVector PelvisRest = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Body_008"), ERigElementType::Bone), true).GetLocation();
	const FVector FrontAxle = (Ter::MuleRig::GetFrontShoulderPivotRest(0) + Ter::MuleRig::GetFrontShoulderPivotRest(1)) * 0.5 - PelvisRest;
	auto ReboundHeight = [&](const double T) { return Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T)).TransformPosition(FrontAxle).Z; };
	TestTrue(TEXT("The open chest reaches its apex before entering the accelerating descent"),
		ReboundHeight(0.64) < ReboundHeight(Ter::MuleRig::GetBulldozerCrest()) && ReboundHeight(Ter::MuleRig::GetBulldozerCrest()) > ReboundHeight(0.78));
	constexpr double Release = Ter::MuleRig::BulldozerToeOff, Epsilon = 0.000001;
	const double PushSpeed = (ReboundHeight(Release) - ReboundHeight(Release - Epsilon)) / Epsilon;
	const double LaunchSpeed = (ReboundHeight(Release + Epsilon) - ReboundHeight(Release)) / Epsilon;
	TestTrue(TEXT("The front shoulders carry the push speed through front-foot release"), FMath::Abs(PushSpeed - LaunchSpeed) < 0.2);
	auto PelvisHeight = [](double T) { return Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T)).GetLocation().Z; };
	const double Crest = Ter::MuleRig::GetBulldozerCrest();
	for (const double T : {0.72, 0.8, 0.95})
	{
		const double Fall = FMath::Square((T - Crest) / (1.0 - Crest));
		TestTrue(TEXT("The lifted pelvis follows a constant-gravity drop from the crest"),
			FMath::IsNearlyEqual(PelvisHeight(T), FMath::Lerp(PelvisHeight(Crest), PelvisHeight(1.0), Fall), 0.00005));
	}
	TestTrue(TEXT("The bulldozer reaches the original two-arm stomp pelvis height"),
		FMath::IsNearlyEqual(PelvisHeight(Ter::MuleRig::BulldozerCrest), Ter::MuleRig::HeavyPlant::BodyPose(Ter::MuleRig::HeavyPlant::Apex).GetLocation().Z, 0.001));
	for (double T = 0.0; T <= 1.0; T += 0.01)
		TestTrue(TEXT("Delaying front-foot release never retimes the body trajectory"),
			Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T, 1.0 / 3.0)).Equals(
				Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(T, 2.0 / 3.0))));
	const FTransform ImpactRest = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, -1));
	const FVector PlantedToe = Ter::MuleRig::GetToeTipRest(0);
	const FVector Shoulder = Ter::MuleRig::GetFrontShoulderPivotRest(0) - PelvisRest;
	double PreviousReach = 0.0;
	for (int32 Frame = 0; Frame <= 24; ++Frame)
	{
		const FTransform Push = Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(Release * Frame / 24.0));
		const double Reach = FVector::Distance(PlantedToe, PelvisRest + Push.TransformPosition(Shoulder));
		TestTrue(TEXT("The planted arm extends from the first part of the stroke"), Reach > PreviousReach);
		PreviousReach = Reach;
	}
	TestTrue(TEXT("The chest rises early before locking into the slam pose"),
		Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(0.38)).GetRotation().RotateVector(FVector::YAxisVector).Z
		> Ter::MuleRig::GetBulldozerPreparationBody(1.0).GetRotation().RotateVector(FVector::YAxisVector).Z);
	auto ImpactBody = [](double Seconds) { return Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerImpactPose(Seconds)); };
	const FTransform Compressed = ImpactBody(0.09);
	const double ContactHeight = ImpactRest.GetLocation().Z;
	TestTrue(TEXT("The chassis compresses eight degrees, rebounds above contact, then takes a smaller second load"),
		FMath::IsNearlyEqual(FMath::RadiansToDegrees(Compressed.GetRotation().AngularDistance(ImpactRest.GetRotation())), 8.0, 0.001)
		&& Compressed.GetLocation().Z < ContactHeight - 30.0 && ImpactBody(0.22).GetLocation().Z > ContactHeight + 8.0
		&& ImpactBody(0.26).GetLocation().Z < ContactHeight - 7.0 && ImpactBody(0.26).GetLocation().Z > Compressed.GetLocation().Z);
	int32 ImpactPeaks = 0;
	double PreviousHeight = 0.0, PreviousSlope = -1.0;
	for (int32 Index = 1; Index <= 44; ++Index)
	{
		const double Height = ImpactBody(Index * 0.005).GetLocation().Z - ImpactRest.GetLocation().Z;
		const double Slope = Height - PreviousHeight;
		if (Slope > 0.0 && PreviousSlope < 0.0) ++ImpactPeaks;
		PreviousSlope = Slope;
		PreviousHeight = Height;
	}
	TestEqual(TEXT("The initial impact compresses once before rebounding"), ImpactPeaks, 1);
	const FTransform SlideRest = Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 1));
	const FQuat SlideRotation = FQuat(-0.029957682, -0.005684827, 0.011959593, 0.999463558).GetNormalized();
	TestTrue(TEXT("The grounded slide stays within five degrees of the prone Blender pose"), SlideRest.GetRotation().AngularDistance(SlideRotation) < FMath::DegreesToRadians(5.0));
	const FTransform Loaded = ImpactBody(Ter::MuleRig::BulldozerDefaultHoldSeconds);
	const FVector RearHip = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Leg_BL_Upper"), ERigElementType::Bone), true).GetLocation() - PelvisRest;
	TestTrue(TEXT("The hind suspension loads over planted feet and extends through the drive without a handoff pop"),
		Loaded.TransformPosition(RearHip).Z < ImpactRest.TransformPosition(RearHip).Z - 5.0
		&& Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 0)).Equals(Loaded)
		&& Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, Ter::MuleRig::BulldozerDriveEnd)).Equals(ImpactRest)
		&& SlideRest.GetLocation().Z < ImpactRest.GetLocation().Z
		&& Ter::MuleRig::GetBulldozerSlideWeight(0.25) == 0.0 && Ter::MuleRig::GetBulldozerSlideWeight(0.60) == 1.0);
	TestTrue(TEXT("The grounded slide carries drag vibration after its landing"), !Ter::MuleRig::GetBulldozerBodyPose(FVector(1, 0, 0.70)).Equals(SlideRest));
	TestTrue(TEXT("A single impulse covers most distance early and decelerates into the slide"),
		Ter::MuleRig::GetBulldozerDashDistanceAlpha(0) == 0 && Ter::MuleRig::GetBulldozerDashDistanceAlpha(1) == 1
		&& Ter::MuleRig::GetBulldozerDashDistanceAlpha(0.5) > 0.5 && Ter::MuleRig::GetBulldozerDashDistanceAlpha(0.1) < 0.1);
	auto DashDistance = [](double T) { return Ter::MuleRig::GetBulldozerDashDistanceAlpha(T); };
	TestTrue(TEXT("The rear-leg drive reaches peak speed at extension and rapidly loses speed after release"),
		DashDistance(0.25) - DashDistance(0.20) > DashDistance(0.10) - DashDistance(0.05)
		&& DashDistance(0.51) - DashDistance(0.50) < 0.55 * (DashDistance(Ter::MuleRig::BulldozerDriveEnd + 0.01) - DashDistance(Ter::MuleRig::BulldozerDriveEnd))
		&& DashDistance(0.75) > 0.96 && FMath::IsNearlyEqual(650.0 * DashDistance(Ter::MuleRig::BulldozerDriveEnd), 182.0, 0.01));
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
	const double Peak = Ter::MuleRig::GetBulldozerCrest();
	const double GatherStart = Ter::MuleRig::GetBulldozerPlaybackProgress(0.58 - 6.0 / 60.0, 0.58, 0.58);
	const double ClosureAtPeak = Ter::MuleRig::GetBulldozerReboundPose(Peak).X;
	TestTrue(TEXT("The front shoulders rear up more than 2.5 metres while the arms begin to gather"),
		ReboundHeight(Peak) - ReboundHeight(0.0) > 250.0 && ClosureAtPeak > 0.0 && ClosureAtPeak < 1.0);
	TestTrue(TEXT("The downswing reaches the authored contact transform"),
		Ter::MuleRig::GetBulldozerBodyPose(Ter::MuleRig::GetBulldozerReboundPose(1.0)).Equals(ImpactRest));
	FVector RearPlants[2];
	FVector PullbackStart, BracedPoints[4];
	FVector PreviousChassis = FVector::ZeroVector;
	double ReleasedElbows[2]{}, GatheredElbows[2]{};
	FQuat ReleasedWrists[2];
	FVector PreviousRearKnee[2]{}, PreviousRearKneeStep[2]{};
	double MaxRearKneeStepChange[2]{};
	double CrestWristHeight = 0.0;
	constexpr int32 PullbackFrame = 108;
	constexpr int32 DashFrame = PullbackFrame + 18;
	constexpr int32 RecoveryFrame = DashFrame + 33;
	constexpr int32 WalkingFrame = RecoveryFrame + 132;
	constexpr int32 CycleFrames = WalkingFrame + 60;
	for (int32 SampleFrame = 0; SampleFrame < 2 * CycleFrames; ++SampleFrame)
	{
		const int32 Frame = SampleFrame % CycleFrames;
		// Exercise the source rig independently of the component's display clock.
		const double Progress = FMath::Clamp((Frame - 36) / 54.0, 0.0, 1.0);
		Context.SetDeltaTime(Frame >= 36 && Frame <= 90 ? Ter::MuleRig::BulldozerAuthoredReboundSeconds / 54.0 : 1.0 / 60.0);
		FVector AttackPose(0, 0, -1);
		FTransform Body;
		if (Frame < 36)
		{
			AttackPose.Z = Ter::MuleRig::BulldozerWindupPose;
			Body = Ter::MuleRig::GetBulldozerPreparationBody(Frame / 35.0);
		}
		else if (Frame < 91)
		{
			AttackPose = Ter::MuleRig::GetBulldozerReboundPose(Progress, 0.0);
			Body = Ter::MuleRig::GetBulldozerBodyPose(AttackPose);
		}
		else
		{
			const double Blend = Frame < WalkingFrame ? 1.0 : 0.0;
			const double Dash = Frame >= DashFrame && Frame < RecoveryFrame ? (Frame - DashFrame) / 32.0 : -1.0;
			AttackPose = FVector(Blend, 0, Dash);
			if (Frame < DashFrame) AttackPose = Ter::MuleRig::GetBulldozerImpactPose((Frame - 90) / 60.0);
			if (Frame >= RecoveryFrame && Frame < WalkingFrame) AttackPose = Ter::MuleRig::GetBulldozerRecoveryPose((Frame - RecoveryFrame) / 131.0);
			Body = Ter::MuleRig::GetBulldozerBodyPose(AttackPose);
		}
		const double Distance = (SampleFrame / CycleFrames) * (650.0 + Ter::MuleRig::BulldozerSlamTravel)
			+ Ter::MuleRig::GetBulldozerSlamTravel(Progress)
			+ (Frame < DashFrame ? 0.0 : Ter::MuleRig::GetBulldozerDashDistanceAlpha((Frame - DashFrame) / 32.0) * 650.0);
		Context.SetToWorldSpaceTransform(FTransform(FVector(0, Distance, 0)));
		FTransform PreviousContacts[4];
		for (int32 Index = 0; Index < 4; ++Index) PreviousContacts[Index] = Hierarchy->GetGlobalTransform(FRigElementKey(ContactControls[Index], ERigElementType::Control), false);
		Hierarchy->ResetPoseToInitial();
		for (int32 Index = 0; Index < 4; ++Index) Hierarchy->SetGlobalTransform(FRigElementKey(ContactControls[Index], ERigElementType::Control), PreviousContacts[Index], false, true);
		Gait.bReset = Frame < WalkingFrame;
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
		if (Frame >= DashFrame + 20 && Frame < RecoveryFrame)
			TestTrue(TEXT("Both hind legs keep the authored slide instead of cycling through walking steps"), Attack.RearSlideWeight == 1.0);
		if (Frame >= 36 && Frame <= 90)
			TestTrue(TEXT("Walking body spring cannot change the attack's planted push or ballistic height"),
				FMath::IsNearlyEqual(Hierarchy->GetGlobalTransform(BodyKey, false).GetLocation().Z,
					Hierarchy->GetGlobalTransform(BodyKey, true).GetLocation().Z + Body.GetLocation().Z, 0.001));
		Mechanism.FrontBarPose = Attack.FrontBarWeight;
		Mechanism.FrontBarLiftPose = Attack.FrontLiftWeight;
		Mechanism.BulldozerPosePhase = Attack.Pose.Z;
		Mechanism.FrontRecoveryProgress = Attack.RecoveryProgress;
		Mechanism.RearSlidePose = Attack.RearSlideWeight;
		Mechanism.FootTargetFL = Attack.FootTargets[0];
		Mechanism.FootTargetFR = Attack.FootTargets[1];
		Mechanism.FootTargetBL = Attack.FootTargets[2];
		Mechanism.FootTargetBR = Attack.FootTargets[3];
		Mechanism.FootFolds = Gait.FootFolds;
		FQuat PreviousHousing[2] = {FQuat::Identity, FQuat::Identity};
		if (Progress > Release && Frame < 90)
			for (int32 Side = 0; Side < 2; ++Side) PreviousHousing[Side] = Mechanism.LegPoses[Side].MidRotation;
		Mechanism.Execute(Context);
		if (Frame >= PullbackFrame && Frame <= DashFrame + 1)
		{
			const FVector Chassis = Context.GetToWorldSpaceTransform().TransformPosition(Hierarchy->GetGlobalTransform(BodyKey, false).GetLocation());
			if (Frame == PullbackFrame) PullbackStart = Chassis;
			else if (Frame <= DashFrame)
			{
				const double Weight = FMath::SmoothStep(double(PullbackFrame), double(DashFrame), double(Frame));
				TestTrue(TEXT("The chassis draws back 34 cm over the final eighteen frames at a constant height"),
					Chassis.Equals(PullbackStart - FVector::YAxisVector * (34.0 * Weight), 0.05));
			}
			else TestTrue(TEXT("The first driving frame moves forward from full compression"), Chassis.Y > PreviousChassis.Y + 0.1);
			PreviousChassis = Chassis;
			if (Frame <= DashFrame)
			{
				static const FName Bones[] = {TEXT("Leg_FL_Lower05"), TEXT("Leg_FR_Lower05"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				static const FVector Points[] = {{33.575,-62.036,-2.132}, {41.708,0.104,4.698}, {-13.047,-41.685,3.398}, {-13.047,-41.685,-3.398}};
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const FVector Point = Context.GetToWorldSpaceTransform().TransformPosition(
						Hierarchy->GetGlobalTransform(FRigElementKey(Bones[Side], ERigElementType::Bone), false).TransformPosition(Points[Side]));
					if (Frame == PullbackFrame) BracedPoints[Side] = Point;
					else TestTrue(FString::Printf(TEXT("Braced contact %d stays fixed in pullback frame %d"), Side, Frame - PullbackFrame),
						FVector::Distance(Point, BracedPoints[Side]) < 0.3);
				}
			}
		}
		if (Frame == 53 || Frame == 55 || Frame == 64 || Frame == 67)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FRigElementKey UpperArmKey(Side == 0 ? TEXT("Leg_FL_Mid") : TEXT("Leg_FR_Mid"), ERigElementType::Bone);
				const FRigElementKey ElbowKey(Side == 0 ? TEXT("Leg_FL_Lower00") : TEXT("Leg_FR_Lower00"), ERigElementType::Bone);
				const FRigElementKey AnkleKey(Side == 0 ? TEXT("Leg_FL_Lower08") : TEXT("Leg_FR_Lower08"), ERigElementType::Bone);
				const FRigElementKey ShoeKey(Side == 0 ? TEXT("Leg_FL_Lower01") : TEXT("Leg_FR_Lower01"), ERigElementType::Bone);
				const FTransform ElbowTransform = Hierarchy->GetGlobalTransform(ElbowKey, false);
				const FVector Proximal = Hierarchy->GetGlobalTransform(UpperArmKey, false).GetLocation() - ElbowTransform.GetLocation();
				const FVector Distal = Hierarchy->GetGlobalTransform(AnkleKey, false).GetLocation() - ElbowTransform.GetLocation();
				const double Elbow = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Proximal.GetSafeNormal(), Distal.GetSafeNormal())));
				const FQuat WristRotation = ElbowTransform.GetRotation().Inverse()
					* Hierarchy->GetGlobalTransform(ShoeKey, false).GetRotation();
				if (Frame == 53)
				{
					TestTrue(TEXT("The front elbow has extension in reserve at toe-off"), Elbow < 165.0);
					ReleasedElbows[Side] = Elbow;
					ReleasedWrists[Side] = WristRotation;
					continue;
				}
				const double Fold = ReleasedElbows[Side] - Elbow;
				const double Wrist = FMath::RadiansToDegrees(ReleasedWrists[Side].AngularDistance(WristRotation));
				if (Frame == 55) TestTrue(FString::Printf(TEXT("The elbow starts folding while the shoe still trails (fold %.1f, wrist %.1f)"), Fold, Wrist),
					Fold > 3.0 && Wrist < 1.0);
				else if (Frame == 64)
				{
					GatheredElbows[Side] = Elbow;
					TestTrue(TEXT("The raised elbows overshoot before the wrists"), Fold > 25.0 && Fold > Wrist + 10.0);
				}
				else TestTrue(TEXT("The wrists finish swinging as the elbows return"), Wrist > 16.0 && Elbow > GatheredElbows[Side] + 2.0);
			}
		}
		if (Frame >= 72 && Frame <= 81)
		{
			const FTransform Wrist = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Leg_FL_Lower05"), ERigElementType::Bone), false);
			const double Height = Wrist.TransformPosition(FVector(33.574791, -62.036316, -2.132398)).Z;
			if (Frame == 72) CrestWristHeight = Height;
			else TestTrue(TEXT("The left wrist threads under the right without a second windup"), Height >= CrestWristHeight - 10.0);
		}
		if (Frame <= DashFrame + 8)
			for (int32 Rear = 0; Rear < 2; ++Rear)
			{
				const FRigElementKey Toe(Rear == 0 ? TEXT("Leg_BL_Lower01") : TEXT("Leg_BR_Lower01"), ERigElementType::Bone);
				const FVector LocalTip = Hierarchy->GetGlobalTransform(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(2 + Rear));
				const FVector WorldTip = Context.GetToWorldSpaceTransform().TransformPosition(Hierarchy->GetGlobalTransform(Toe, false).TransformPosition(LocalTip));
				if (Frame == 0) RearPlants[Rear] = WorldTip;
				const FTerMuleLegPoseState& Plant = Mechanism.LegPoses[2 + Rear];
				const double Drift = Plant.bRearDrivePlant ? FVector::Dist2D(Plant.RearDriveWorld, Context.GetToWorldSpaceTransform().TransformPosition(
					Hierarchy->GetGlobalTransform(Toe, false).TransformPosition(Plant.RearDriveLocal))) : FVector::Dist2D(WorldTip, RearPlants[Rear]);
				TestTrue(FString::Printf(TEXT("The rear foothold stays planted through peak dash speed (frame %d, side %d, %.2fcm)"), Frame, Rear, Drift), Drift < 1.0);
				if (Frame > 0)
				{
					const double Sole = Ter::MuleRig::GetBulldozerRearSoleHeight(2 + Rear, Hierarchy->GetGlobalTransform(Toe, false), FVector::UpVector);
					TestTrue(FString::Printf(TEXT("Rear tread stays on the support plane (frame %d side %d, %.2fcm)"), Frame, Rear, Sole), FMath::Abs(Sole) < 1.0);
				}
				if (Frame <= 36 + 54 * Peak)
				{
					const FRigElementKey Hip(Rear == 0 ? TEXT("Leg_BL_Upper") : TEXT("Leg_BR_Upper"), ERigElementType::Bone);
					const FRigElementKey Mid(Rear == 0 ? TEXT("Leg_BL_Mid") : TEXT("Leg_BR_Mid"), ERigElementType::Bone);
					const FRigElementKey Knee(Rear == 0 ? TEXT("Leg_BL_Lower00") : TEXT("Leg_BR_Lower00"), ERigElementType::Bone);
					TestTrue(TEXT("The lifting hind leg remains inside its mechanical travel"),
						MuleLegTravelIsValid(Hierarchy.Get(), Hierarchy->GetIndex(Hip), Hierarchy->GetIndex(Mid), Hierarchy->GetIndex(Knee)));
					const double Rise = Hierarchy->GetGlobalTransform(Hip, false).GetLocation().Z - Hierarchy->GetGlobalTransform(Hip, true).GetLocation().Z;
					if (Frame == FMath::FloorToInt(36 + 54 * Peak)) TestTrue(TEXT("The grounded hind legs extend and lift the rear bearings at the crest"), Rise > 195.0);
					if (Frame == 35) TestTrue(TEXT("The hind suspension takes the load during anticipation"), Rise < -20.0);
				}
			}
		if (Frame == RecoveryFrame - 1)
			for (int32 Rear = 0; Rear < 2; ++Rear)
			{
				const FRigElementKey Knee(Rear == 0 ? TEXT("Leg_BL_Lower00") : TEXT("Leg_BR_Lower00"), ERigElementType::Bone);
				const FVector Expected = Rear == 0 ? FVector(123.042787, -270.741503, 93.890808) : FVector(-120.064219, -272.495762, 94.191399);
				TestTrue(FString::Printf(TEXT("The trailing rear bearing matches its grounded glide key (frame %d side %d, %s)"), SampleFrame, Rear, *Hierarchy->GetGlobalTransform(Knee, false).GetLocation().ToString()), FVector::Distance(Hierarchy->GetGlobalTransform(Knee, false).GetLocation(), Expected) < 0.1);
			}
		if (Frame >= 91 && Frame < RecoveryFrame)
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
		if (Frame >= 36 && Progress <= Release)
		{
			TestTrue(TEXT("Both front soles drive the chassis before toe-off"), Attack.FrontBarWeight == 0.0 && Attack.FrontLiftWeight == 0.0);
			if ((Frame + 1 - 36) / 54.0 > Release) TestTrue(TEXT("The front soles drive the shoulders through a long stroke before release"),
				ReboundHeight(Release) - ReboundHeight(0.0) > 175.0);
		}
		if (Progress > Release && Frame < 90 && (Attack.FrontBarWeight > 0.0 || Attack.FrontLiftWeight == 1.0))
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Mid = Hierarchy->GetIndex(FRigElementKey(Side == 0 ? TEXT("Leg_FL_Mid") : TEXT("Leg_FR_Mid"), ERigElementType::Bone));
				const FQuat Initial = Hierarchy->GetLocalTransformByIndex(Mid, true).GetRotation();
				const FVector Axis = Hierarchy->GetGlobalTransformByIndex(Mid, true).GetRotation().UnrotateVector(Ter::MuleRig::GetFrontHousingAxisRest(Side));
				double WristWeight;
				const double Expected = Ter::MuleRig::GetBulldozerClosingHinges(Side, Mechanism.LegPoses[Side].ReturnAngles, Attack.FrontBarWeight, Attack.Pose.Z, WristWeight).Z;
				const FQuat Goal = Initial * FQuat(Axis, Expected);
				const double Travel = PreviousHousing[Side].AngularDistance(Goal);
				const double Fraction = Travel > UE_SMALL_NUMBER ? FMath::Min(1.0, FMath::DegreesToRadians(720.0) * Context.GetDeltaTime() / Travel) : 1.0;
				const FQuat Limited = FQuat::Slerp(PreviousHousing[Side], Goal, Fraction);
				TestTrue(FString::Printf(TEXT("The housing follows its authored inward bearing within actuator speed (frame %d side %d)"), Frame, Side),
					Limited.AngularDistance(Hierarchy->GetLocalTransformByIndex(Mid, false).GetRotation()) < FMath::DegreesToRadians(0.1));
			}
		if (Progress > Release && Frame <= 90)
		{
			if (Progress <= GatherStart)
				TestTrue(TEXT("The arms stay uncrossed as the loaded toes roll free"), Attack.FrontBarWeight == 0.0
					&& Attack.FrontLiftWeight > 0.0);
			else
				TestTrue(TEXT("The arms draw in before the crest and continue through descent"), Attack.FrontBarWeight > 0.0);
		}
		if (Frame >= 1 && Frame <= 90)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FRigElementKey Shoe(Side == 0 ? TEXT("Leg_FL_Lower01") : TEXT("Leg_FR_Lower01"), ERigElementType::Bone);
				const double Floor = Gait.FootTargets[Side].GetLocation().Z - Ter::MuleRig::GetToeTipRest(Side).Z;
				const double Clearance = Ter::MuleRig::GetBulldozerRearSoleHeight(Side, Hierarchy->GetGlobalTransform(Shoe, false), FVector::UpVector) - Floor;
				// The shoe rolls across its tread. Its gait marker can move vertically while the sole stays planted.
				const bool bSupporting = Attack.FrontBarWeight == 0.0 && Attack.FrontLiftWeight == 0.0;
				TestTrue(FString::Printf(TEXT("The actual forefoot tread supports the lift and clears the ground after release (frame %d side %d, %.3fcm)"), SampleFrame, Side, Clearance),
					bSupporting ? FMath::Abs(Clearance) <= 0.1 : Clearance >= -0.1);
			}
		if (Frame == 70)
			for (int32 Side = 0; Side < 2; ++Side)
			{
				static const FName Toes[] = {TEXT("Leg_FL_Lower01"), TEXT("Leg_FR_Lower01"), TEXT("Leg_BL_Lower01"), TEXT("Leg_BR_Lower01")};
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Toes[Side], ERigElementType::Bone));
				const FVector LocalTip = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				TestTrue(FString::Printf(TEXT("Both extended feet clear the ground (frame %d side %d)"), SampleFrame, Side),
					Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(LocalTip).Z > Gait.FootTargets[Side].GetLocation().Z + 10.0);
			}
		if (Frame >= 82 && Frame <= 90)
		{
			TestTrue(TEXT("The bar closes on descent and stays crossed until impact"), Attack.FrontBarWeight == 1.0 && Attack.FrontLiftWeight == 0.0);
		}
		if (Frame >= DashFrame - 3 && Frame < DashFrame)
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
		if (Frame >= 82 && Frame < RecoveryFrame)
		{
			// Mesh-space witnesses of the low wrist. Its mate retains the artist's higher fold.
			const FRigElementKey Left05(TEXT("Leg_FL_Lower05"), ERigElementType::Bone), Left08(TEXT("Leg_FL_Lower08"), ERigElementType::Bone);
			const FTransform Plate = Hierarchy->GetGlobalTransform(Left05, false);
			const FVector Edges[] = { Plate.TransformPosition(FVector(33.574791, -62.036316, -2.132398)),
				Plate.TransformPosition(FVector(41.707756, -7.870389, -1.503120)), Plate.TransformPosition(FVector(41.708321, -7.767395, 2.120534)),
				Hierarchy->GetGlobalTransform(Left08, false).TransformPosition(FVector(39.750561, 4.855425, -11.516488)) };
			FVector Lowest = Edges[0];
			for (const FVector& Edge : Edges) if (Edge.Z < Lowest.Z) Lowest = Edge;
			if (Frame < 90)
				TestTrue(TEXT("The low wrist remains clear until impact"), Lowest.Z > Ter::MuleRig::BulldozerFloorZ + 1.0);
			else
				TestTrue(FString::Printf(TEXT("The low plate and the ground shock agree (frame %d)"), Frame),
					FMath::Abs(Lowest.Z - Ter::MuleRig::BulldozerFloorZ) < 0.3 && FVector::Distance(Lowest, Ter::MuleRig::GetBulldozerGroundContact(Body)) < 0.3);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector4d Original = (Side == 0 ? FVector4d(-49.516429,13.850222,90.566391,-15.970698) : FVector4d(-33.977726,-4.152265,-104.551791,9.877234)) * (UE_DOUBLE_PI / 180.0);
				TestTrue(TEXT("Both authored arms retain their independent Blender bearings"), Ter::MuleRig::GetBulldozerJointAngles(Side).Equals(Original, 0.000001));
				const int32 Toe = Hierarchy->GetIndex(FRigElementKey(Side == 0 ? TEXT("Leg_FL_Lower01") : TEXT("Leg_FR_Lower01"), ERigElementType::Bone));
				const FVector RestPoint = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(Side));
				const FVector Tip = Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(RestPoint);
				const double ReachRemaining = FVector::Distance(Tip, Ter::MuleRig::GetBulldozerToeContact(Side, Body));
				if (Frame < 90)
					TestTrue(TEXT("The arms stay crossed with shoulder travel left before contact"),
						Tip.X * (Side == 0 ? -1.0 : 1.0) > 80.0 && ReachRemaining > (Frame == 82 ? 30.0 : 2.0));
				else
					TestTrue(TEXT("The crossed toes follow their authored contact and push"), ReachRemaining < 0.3);
			}
		}
		if (Frame >= RecoveryFrame && Frame < WalkingFrame)
			for (int32 Side = 0; Side < 4; ++Side)
			{
				if (Side >= 2)
				{
					const int32 Rear = Side - 2;
					const FRigElementKey Knee(Side == 2 ? TEXT("Leg_BL_Lower00") : TEXT("Leg_BR_Lower00"), ERigElementType::Bone);
					const FVector Position = Hierarchy->GetGlobalTransform(Knee, false).GetLocation();
					const FVector Step = Position - PreviousRearKnee[Rear];
					if (Frame >= RecoveryFrame + 2)
						MaxRearKneeStepChange[Rear] = FMath::Max(MaxRearKneeStepChange[Rear], (Step - PreviousRearKneeStep[Rear]).Size());
					PreviousRearKnee[Rear] = Position;
					PreviousRearKneeStep[Rear] = Step;
				}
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
		if (Frame == WalkingFrame)
			for (int32 Side = 0; Side < 2; ++Side)
				TestTrue(TEXT("Walking inherits the recovery footholds without snapping outward"), FVector::Dist2D(Gait.FootTargets[Side].GetLocation(), Ter::MuleRig::GetBulldozerRecoveryContact(Side)) < 0.1);
		if (Frame == CycleFrames - 1)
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
	for (int32 Rear = 0; Rear < 2; ++Rear)
		TestTrue(FString::Printf(TEXT("Rear knee %d rises without a one-frame jump (peak change in travel %.2f cm/frame^2 at 60 Hz)"), Rear, MaxRearKneeStepChange[Rear]),
			MaxRearKneeStepChange[Rear] < 10.0);
	AddInfo(FString::Printf(TEXT("Bulldozer bar across=%.3f vertical=%.3f contact=%.3fcm"), Across / Samples, Vertical / Samples, ContactError / Samples));
	TestTrue(FString::Printf(TEXT("The closed front bar reaches sideways across the body (FL %.3f FR %.3f, vertical %.3f, contact %.3fcm)"), SideAcross[0] * 2 / Samples, SideAcross[1] * 2 / Samples, Vertical / Samples, ContactError / Samples), Across / Samples > 0.8);
	TestTrue(TEXT("The closed front bar stays close to horizontal"), Vertical / Samples < 0.3);
	TestTrue(FString::Printf(TEXT("The attack matches its authored contacts (%.3fcm)"), ContactError / Samples), ContactError / Samples < 2.0);
	{
		// A homing bulldozer turns about its rest hind midpoint (the carrier's pivot). Its rear feet stay planted on twisting
		// ankles through a small turn, then step one at a time, each landing past its turned stance.
		using namespace Ter::MuleRig;
		FRigUnit_MuleBulldozer Turning;
		for (int32 Index = 0; Index < 4; ++Index) Turning.WalkingTargets.Add(FTransform(GetToeTipRest(Index)));
		Turning.Pose = GetBulldozerReboundPose(0.5);
		Turning.BodyPresentation = GetBulldozerBodyPose(Turning.Pose);
		const FVector Pivot = (GetToeTipRest(2) + GetToeTipRest(3)) * 0.5;
		auto TurnedWorld = [&](double Degrees)
		{
			const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Degrees));
			return FTransform(Rotation, Pivot - Rotation.RotateVector(Pivot));
		};
		auto Run = [&](double Degrees)
		{
			Context.SetToWorldSpaceTransform(TurnedWorld(Degrees));
			Hierarchy->ResetPoseToInitial();
			Turning.Execute(Context);
		};
		Run(0.0);
		Run(15.0);
		TestTrue(TEXT("A 15 degree turn keeps both rear feet planted"), Turning.RearStepper == INDEX_NONE);
		Run(30.0);
		const int32 First = Turning.RearStepper;
		TestTrue(TEXT("A 30 degree turn lifts one rear foot"), First == 2 || First == 3);
		if (First == 2 || First == 3)
		{
			const FVector Home = TurnedWorld(30.0).TransformPosition(GetToeTipRest(First));
			const FVector Expected = Home + (Home - GetToeTipRest(First)).GetSafeNormal2D() * HindStepLead;
			bool bLanded = false;
			for (int32 Frame = 0; Frame < 40 && !bLanded; ++Frame)
			{
				Run(30.0);
				bLanded = Turning.bRearLandedThisFrame;
			}
			TestTrue(FString::Printf(TEXT("The rear foot lands past its turned stance (%.2fcm off)"), FVector::Dist(Turning.PlantWorld[First], Expected)),
				bLanded && FVector::Dist(Turning.PlantWorld[First], Expected) < 0.5);
			Run(30.0);
			TestTrue(TEXT("The other rear foot follows once the first is down"), Turning.RearStepper == 5 - First);
		}
		Context.SetToWorldSpaceTransform(FTransform::Identity);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleComboStepLegTest, "Ter.SilkTrap.MuleComboStepLegs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleComboStepLegTest::RunTest(const FString& Parameters)
{
	// Runs the combo through gait, strike arms and leg solver while the body steps toward a target the way the carrier
	// does: a strike turning away from the planted forefoot pivots about the hind legs, one turning toward it 150cm behind
	// that foot. Turning about the body instead swung the planted right toe across under the chest during the left strike,
	// beyond the leg's reach, and the finisher rose from that contorted leg.
	namespace Combo = Ter::MuleRig::ComboStomp;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed"));
	if (!TestNotNull(TEXT("Reviewed MULE skeleton"), Mesh)) return false;
	const auto Simulate = [&](const TCHAR* Label, const double (&Yaws)[3], const double Advance)
	{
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
		const int32 Upper = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Upper"), ERigElementType::Bone));
		const int32 Mid = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Mid"), ERigElementType::Bone));
		const int32 Knee = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Lower00"), ERigElementType::Bone));
		const int32 Toe = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FR_Lower01"), ERigElementType::Bone));
		const FVector ToeOffset = Hierarchy->GetGlobalTransformByIndex(Toe, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(1));
		const int32 ToeL = Hierarchy->GetIndex(FRigElementKey(TEXT("Leg_FL_Lower01"), ERigElementType::Bone));
		const FVector ToeOffsetL = Hierarchy->GetGlobalTransformByIndex(ToeL, true).InverseTransformPosition(Ter::MuleRig::GetToeTipRest(0));
		double WorstL = 0.0, WorstTimeL = 0.0;
		FControlRigExecuteContext Context;
		Context.Hierarchy = Hierarchy.Get();
		Context.SetDeltaTime(1.0 / 60.0);
		FRigUnit_MuleGait Gait;
		Gait.MaxBodySpeed = 0.0;
		Gait.BodyFollowHalfLife = 0.0;
		FRigUnit_MuleComboStompFoot Arms[2];
		Arms[1].bRight = true;
		FRigUnit_MuleMechanism Mechanism;
		Mechanism.bSolveBody = Mechanism.bSolveWires = false;
		Mechanism.bUseLocomotorTargets = Mechanism.bTargetsAreFootTips = true;
		Mechanism.Iterations = 24;
		Mechanism.Precision = 0.05;
		// The carrier's strike steps, in rig space: +Y forward, a positive turn about +Z is clockwise.
		FTransform Body = FTransform::Identity;
		const FVector Local[2] = {Ter::MuleRig::GetStompToeTip(0), Ter::MuleRig::GetStompToeTip(1)};
		FVector Contacts[2] = {Local[0], Local[1]};
		FTransform StepStart;
		FVector StepPivot, StepFrom, StepTo;
		FQuat StepTurn;
		double Worst = 0.0, WorstTime = 0.0;
		int32 Invalid = 0;
		double FirstInvalid = -1.0;
		const double Lifts[3] = {Combo::WeightTransfer, Combo::ImpactTimes[0] + Combo::WeightTransfer, Combo::ImpactTimes[1] + Combo::WeightTransfer};
		constexpr double Step = 1.0 / 60.0;
		for (int32 Frame = 0; Frame * Step < Combo::End; ++Frame)
		{
			const double Time = (Frame + 1) * Step;
			const double Previous = Frame * Step;
			for (int32 Beat = 0; Beat < 3; ++Beat)
			{
				const double Impact = Combo::ImpactTimes[Beat];
				if (Time < Lifts[Beat] || Previous >= Impact) continue;
				const int32 Side = Combo::IsRight(Beat) ? 1 : 0;
				if (Previous < Lifts[Beat])
				{
					StepStart = Body;
					const bool bOutside = (Yaws[Beat] > 0.0) == (Side == 1);
					StepPivot = bOutside ? Body.TransformPosition((Ter::MuleRig::GetToeTipRest(2) + Ter::MuleRig::GetToeTipRest(3)) * 0.5)
						: Contacts[1 - Side] - Body.GetRotation().RotateVector(FVector::YAxisVector) * 150.0;
					StepPivot.Z = Body.GetLocation().Z;
					StepTurn = FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaws[Beat]));
					const FQuat FinalRotation = StepTurn * Body.GetRotation();
					const FTransform Final(FinalRotation, StepPivot + StepTurn.RotateVector(Body.GetLocation() - StepPivot)
						+ FinalRotation.RotateVector(FVector::YAxisVector) * Advance);
					StepFrom = Contacts[Side];
					StepTo = Final.TransformPosition(Local[Side]);
				}
				const double S = FMath::SmoothStep(Lifts[Beat], Impact, FMath::Min(Time, Impact));
				const FQuat Turn = FQuat::Slerp(FQuat::Identity, StepTurn, S);
				const FQuat FinalRotation = StepTurn * StepStart.GetRotation();
				Body = FTransform(Turn * StepStart.GetRotation(), StepPivot + Turn.RotateVector(StepStart.GetLocation() - StepPivot)
					+ FinalRotation.RotateVector(FVector::YAxisVector) * (Advance * S));
				Contacts[Side] = FMath::Lerp(StepFrom, StepTo, S);
			}
			Context.SetToWorldSpaceTransform(Body);
			Hierarchy->ResetPoseToInitial();
			Gait.ComboStompTime = Time;
			Gait.BodyPresentation = Combo::BodyPose(Time);
			Gait.Execute(Context);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				Arms[Side].Grounded = Gait.FootTargets[Side];
				Arms[Side].Contact = Body.InverseTransformPosition(Contacts[Side]);
				Arms[Side].Time = Time;
				Arms[Side].Execute(Context);
			}
			Mechanism.FootTargetFL = Arms[0].Result;
			Mechanism.FootTargetFR = Arms[1].Result;
			Mechanism.FootTargetBL = Gait.FootTargets[2];
			Mechanism.FootTargetBR = Gait.FootTargets[3];
			Mechanism.FootFolds = Gait.FootFolds;
			Mechanism.AnkleCompressions = Gait.AnkleCompressions;
			Mechanism.ComboStompTime = Time;
			Mechanism.Execute(Context);
			const double Error = FVector::Distance(Hierarchy->GetGlobalTransformByIndex(Toe, false).TransformPosition(ToeOffset),
				Arms[1].Result.GetLocation());
			const double ErrorL = FVector::Distance(Hierarchy->GetGlobalTransformByIndex(ToeL, false).TransformPosition(ToeOffsetL),
				Arms[0].Result.GetLocation());
			if (ErrorL > WorstL)
			{
				WorstL = ErrorL;
				WorstTimeL = Time;
			}
			if (Error > Worst)
			{
				Worst = Error;
				WorstTime = Time;
			}
			if (!MuleLegTravelIsValid(Hierarchy.Get(), Upper, Mid, Knee))
			{
				if (FirstInvalid < 0.0) FirstInvalid = Time;
				++Invalid;
			}
		}
		// A full outward turn about the hind legs leaves the planted toe a few centimetres short of its contact, a slight
		// slip; the failure this guards against left it about 90cm off.
		TestTrue(FString::Printf(TEXT("%s: the right foreleg reaches its strike targets (worst %.2fcm at %.3fs)"), Label, Worst, WorstTime),
			Worst < 5.0);
		TestTrue(FString::Printf(TEXT("%s: the left foreleg reaches its strike targets (worst %.2fcm at %.3fs)"), Label, WorstL, WorstTimeL),
			WorstL < 5.0);
		TestTrue(FString::Printf(TEXT("%s: the right foreleg stays within its travel (%d frames out, first %.3fs)"), Label, Invalid, FirstInvalid),
			Invalid == 0);
	};
	Simulate(TEXT("In place"), {0.0, 0.0, 0.0}, 0.0);
	Simulate(TEXT("Clockwise"), {30.0, 10.0, 30.0}, 100.0);
	Simulate(TEXT("Counter-clockwise"), {-10.0, -30.0, -10.0}, 100.0);
	return true;
}

#endif
