// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"

#include "Rigs/RigHierarchy.h"

namespace Ter::MuleRig
{
	static const FVector LocalX = FVector::XAxisVector;
	static const FVector LocalY = FVector::YAxisVector;

	static FRigElementKey Bone(const FName Name)
	{
		return FRigElementKey(Name, ERigElementType::Bone);
	}

	static FRigElementKey Control(const FName Name)
	{
		return FRigElementKey(Name, ERigElementType::Control);
	}

	static bool Has(const URigHierarchy* Hierarchy, const FRigElementKey& Key)
	{
		return Hierarchy != nullptr && Hierarchy->GetIndex(Key) != INDEX_NONE;
	}

	static FName LegName(const TCHAR* Side, const TCHAR* Part)
	{
		return FName(*FString::Printf(TEXT("Leg_%s_%s"), Side, Part));
	}

	static FName BreakerName(const TCHAR* Side, const TCHAR* Part)
	{
		return FName(*FString::Printf(TEXT("brk_Leg_%s_%s"), Side, Part));
	}

	static double ExtractTwistAngle(
		const URigHierarchy* Hierarchy,
		const FRigElementKey& Key,
		const FVector& Axis)
	{
		const FQuat Initial = Hierarchy->GetLocalTransform(Key, true).GetRotation().GetNormalized();
		const FQuat Current = Hierarchy->GetLocalTransform(Key, false).GetRotation().GetNormalized();
		FQuat Delta = Initial.Inverse() * Current;
		Delta.Normalize();

		const FVector DeltaVector(Delta.X, Delta.Y, Delta.Z);
		const FVector Projected = Axis * FVector::DotProduct(DeltaVector, Axis);
		FQuat Twist(Projected.X, Projected.Y, Projected.Z, Delta.W);
		if (Twist.SizeSquared() <= UE_DOUBLE_SMALL_NUMBER)
		{
			return 0.0;
		}
		Twist.Normalize();
		if (Twist.W < 0.0)
		{
			Twist.X *= -1.0;
			Twist.Y *= -1.0;
			Twist.Z *= -1.0;
			Twist.W *= -1.0;
		}

		const double SinHalf = FVector::DotProduct(FVector(Twist.X, Twist.Y, Twist.Z), Axis);
		return FMath::UnwindRadians(2.0 * FMath::Atan2(SinHalf, Twist.W));
	}

	static void SetLocalAxisAngle(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Key,
		const FVector& Axis,
		double Angle,
		bool bAffectChildren = true)
	{
		FTransform Local = Hierarchy->GetLocalTransform(Key, true);
		const FQuat Rotation = Local.GetRotation().GetNormalized() * FQuat(Axis, Angle);
		Local.SetRotation(Rotation.GetNormalized());
		Hierarchy->SetLocalTransform(Key, Local, false, bAffectChildren);
	}

	static void SetInitialLocal(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Key,
		bool bAffectChildren = true)
	{
		Hierarchy->SetLocalTransform(Key, Hierarchy->GetLocalTransform(Key, true), false, bAffectChildren);
	}

	static FVector CurrentRestPoint(
		const URigHierarchy* Hierarchy,
		const FRigElementKey& Driver,
		const FVector& InitialGlobalPoint)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransform(Driver, true);
		const FTransform Current = Hierarchy->GetGlobalTransform(Driver, false);
		return Current.TransformPosition(Initial.InverseTransformPosition(InitialGlobalPoint));
	}

	static double SignedAngleAroundAxis(
		const FVector& From,
		const FVector& To,
		const FVector& Axis)
	{
		FVector FromProjected = From - Axis * FVector::DotProduct(From, Axis);
		FVector ToProjected = To - Axis * FVector::DotProduct(To, Axis);
		if (!FromProjected.Normalize() || !ToProjected.Normalize())
		{
			return 0.0;
		}
		return FMath::Atan2(
			FVector::DotProduct(Axis, FVector::CrossProduct(FromProjected, ToProjected)),
			FVector::DotProduct(FromProjected, ToProjected));
	}

	static void RotateHingeTowardsPoint(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Joint,
		const FVector& Effector,
		const FVector& Target)
	{
		FTransform JointTransform = Hierarchy->GetGlobalTransform(Joint, false);
		const FVector Origin = JointTransform.GetLocation();
		const FVector Axis = JointTransform.GetRotation().RotateVector(LocalX).GetSafeNormal();
		const double Angle = SignedAngleAroundAxis(Effector - Origin, Target - Origin, Axis);
		if (FMath::Abs(Angle) <= UE_DOUBLE_SMALL_NUMBER)
		{
			return;
		}
		JointTransform.SetRotation((FQuat(Axis, Angle) * JointTransform.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransform(Joint, JointTransform, false, true);
	}

	static void RotateBallTowardsPoint(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Joint,
		const FVector& Effector,
		const FVector& Target)
	{
		FTransform JointTransform = Hierarchy->GetGlobalTransform(Joint, false);
		FVector ToEffector = Effector - JointTransform.GetLocation();
		FVector ToTarget = Target - JointTransform.GetLocation();
		if (!ToEffector.Normalize() || !ToTarget.Normalize())
		{
			return;
		}
		const FQuat Delta = FQuat::FindBetweenNormals(ToEffector, ToTarget);
		JointTransform.SetRotation((Delta * JointTransform.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransform(Joint, JointTransform, false, true);
	}

	static FVector BoneTail(
		const URigHierarchy* Hierarchy,
		const FRigElementKey& BoneKey,
		const FVector& InitialTail)
	{
		return CurrentRestPoint(Hierarchy, BoneKey, InitialTail);
	}

	static double SolveTwoHingeLoop(
		URigHierarchy* Hierarchy,
		const FRigElementKey& JointA,
		const FRigElementKey& JointB,
		const FVector& InitialEffectorTail,
		const FVector& Target,
		int32 Iterations,
		double Precision)
	{
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			FVector Effector = BoneTail(Hierarchy, JointB, InitialEffectorTail);
			if (FVector::DistSquared(Effector, Target) <= FMath::Square(Precision))
			{
				break;
			}
			RotateHingeTowardsPoint(Hierarchy, JointB, Effector, Target);
			Effector = BoneTail(Hierarchy, JointB, InitialEffectorTail);
			RotateHingeTowardsPoint(Hierarchy, JointA, Effector, Target);
		}
		return FVector::Distance(BoneTail(Hierarchy, JointB, InitialEffectorTail), Target);
	}

	static double SolveLeg(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Upper,
		const FRigElementKey& Lower00,
		const FRigElementKey& Lower08,
		const FVector& Target,
		int32 Iterations,
		double Precision)
	{
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			FVector Effector = Hierarchy->GetGlobalTransform(Lower08, false).GetLocation();
			if (FVector::DistSquared(Effector, Target) <= FMath::Square(Precision))
			{
				break;
			}
			RotateHingeTowardsPoint(Hierarchy, Lower00, Effector, Target);
			Effector = Hierarchy->GetGlobalTransform(Lower08, false).GetLocation();
			RotateBallTowardsPoint(Hierarchy, Upper, Effector, Target);
		}
		return FVector::Distance(Hierarchy->GetGlobalTransform(Lower08, false).GetLocation(), Target);
	}

	// Same CCD as SolveLeg, but the effector is a point carried by EffectorBone (e.g. the toe tip),
	// so every step directly reduces the toe error instead of chasing a derived ankle target.
	static double SolveLegToPoint(
		URigHierarchy* Hierarchy,
		const FRigElementKey& Upper,
		const FRigElementKey& Lower00,
		const FRigElementKey& EffectorBone,
		const FVector& EffectorRest,
		const FVector& Target,
		int32 Iterations,
		double Precision)
	{
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			FVector Effector = CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest);
			if (FVector::DistSquared(Effector, Target) <= FMath::Square(Precision))
			{
				break;
			}
			RotateHingeTowardsPoint(Hierarchy, Lower00, Effector, Target);
			Effector = CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest);
			RotateBallTowardsPoint(Hierarchy, Upper, Effector, Target);
		}
		return FVector::Distance(CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest), Target);
	}

	static void AimHingeFromRest(
		URigHierarchy* Hierarchy,
		const FRigElementKey& BoneKey,
		const FVector& CurrentTarget,
		const FVector& InitialTarget)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransform(BoneKey, true);
		FVector AimLocal = Initial.GetRotation().UnrotateVector(InitialTarget - Initial.GetLocation());
		if (!AimLocal.Normalize())
		{
			return;
		}

		FTransform Current = Hierarchy->GetGlobalTransform(BoneKey, false);
		const FVector Axis = Current.GetRotation().RotateVector(LocalX).GetSafeNormal();
		const FVector CurrentAim = Current.GetRotation().RotateVector(AimLocal);
		const double Angle = SignedAngleAroundAxis(CurrentAim, CurrentTarget - Current.GetLocation(), Axis);
		Current.SetRotation((FQuat(Axis, Angle) * Current.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransform(BoneKey, Current, false, true);
	}

	static FVector SolveSlider(
		const FVector& RailHead,
		const FVector& RailAxis,
		double RailLength,
		const FVector& Pin,
		double RodLength)
	{
		const FVector ToPin = Pin - RailHead;
		const double Along = FVector::DotProduct(ToPin, RailAxis);
		const double PerpendicularSquared = FMath::Max(0.0, ToPin.SizeSquared() - FMath::Square(Along));
		const double RadiusSquared = FMath::Square(RodLength);
		// Blender: MCH_10_rail_* is IK-locked with ik_stretch=1.0, so the rail only stretches/shrinks.
		// Lower10 is therefore free to slide beyond the rest length (no upper clamp).
		if (PerpendicularSquared > RadiusSquared)
		{
			return RailHead + RailAxis * FMath::Max(Along, 0.0);
		}

		const double Offset = FMath::Sqrt(FMath::Max(0.0, RadiusSquared - PerpendicularSquared));
		const double RootA = Along + Offset;
		const double RootB = Along - Offset;
		const double Selected =
			FMath::Abs(RootA - RailLength) <= FMath::Abs(RootB - RailLength) ? RootA : RootB;
		return RailHead + RailAxis * FMath::Max(Selected, 0.0);
	}

	static double SolveWire(
		URigHierarchy* Hierarchy,
		const TArray<FRigElementKey>& Chain,
		const FVector& InitialTarget,
		const FRigElementKey& TargetSpace,
		int32 Iterations,
		double Precision)
	{
		if (Chain.IsEmpty())
		{
			return 0.0;
		}

		const FVector Target = CurrentRestPoint(Hierarchy, TargetSpace, InitialTarget);
		const int32 BoneCount = Chain.Num();
		TArray<FVector> Positions;
		Positions.SetNum(BoneCount + 1);
		TArray<double> Lengths;
		Lengths.SetNum(BoneCount);

		for (int32 Index = 0; Index < BoneCount; ++Index)
		{
			Positions[Index] = Hierarchy->GetGlobalTransform(Chain[Index], false).GetLocation();
			const FVector InitialStart = Hierarchy->GetGlobalTransform(Chain[Index], true).GetLocation();
			const FVector InitialEnd = Index + 1 < BoneCount
				? Hierarchy->GetGlobalTransform(Chain[Index + 1], true).GetLocation()
				: InitialTarget;
			Lengths[Index] = FVector::Distance(InitialStart, InitialEnd);
		}
		Positions[BoneCount] = Target;

		const FVector Root = Positions[0];
		double TotalLength = 0.0;
		for (const double Length : Lengths)
		{
			TotalLength += Length;
		}

		if (FVector::Distance(Root, Target) >= TotalLength - UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			const FVector Direction = (Target - Root).GetSafeNormal();
			Positions[0] = Root;
			for (int32 Index = 0; Index < BoneCount; ++Index)
			{
				Positions[Index + 1] = Positions[Index] + Direction * Lengths[Index];
			}
		}
		else
		{
			for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
			{
				Positions[BoneCount] = Target;
				for (int32 Index = BoneCount - 1; Index >= 0; --Index)
				{
					const FVector Direction = (Positions[Index] - Positions[Index + 1]).GetSafeNormal();
					Positions[Index] = Positions[Index + 1] + Direction * Lengths[Index];
				}

				Positions[0] = Root;
				for (int32 Index = 0; Index < BoneCount; ++Index)
				{
					const FVector Direction = (Positions[Index + 1] - Positions[Index]).GetSafeNormal();
					Positions[Index + 1] = Positions[Index] + Direction * Lengths[Index];
				}

				if (FVector::DistSquared(Positions[BoneCount], Target) <= FMath::Square(Precision))
				{
					break;
				}
			}
		}

		for (int32 Index = 0; Index < BoneCount; ++Index)
		{
			const FTransform Initial = Hierarchy->GetGlobalTransform(Chain[Index], true);
			const FVector InitialEnd = Index + 1 < BoneCount
				? Hierarchy->GetGlobalTransform(Chain[Index + 1], true).GetLocation()
				: InitialTarget;
			FVector AimLocal = Initial.GetRotation().UnrotateVector(InitialEnd - Initial.GetLocation());
			AimLocal.Normalize();

			FTransform Current = Hierarchy->GetGlobalTransform(Chain[Index], false);
			const FVector CurrentAim = Current.GetRotation().RotateVector(AimLocal).GetSafeNormal();
			const FVector DesiredAim = (Positions[Index + 1] - Positions[Index]).GetSafeNormal();
			const FQuat Delta = FQuat::FindBetweenNormals(CurrentAim, DesiredAim);
			Current.SetLocation(Positions[Index]);
			Current.SetRotation((Delta * Current.GetRotation()).GetNormalized());
			Hierarchy->SetGlobalTransform(Chain[Index], Current, false, false);
		}

		const FTransform Last = Hierarchy->GetGlobalTransform(Chain.Last(), false);
		FVector LastAimLocal = Hierarchy->GetGlobalTransform(Chain.Last(), true).GetRotation().UnrotateVector(
			InitialTarget - Hierarchy->GetGlobalTransform(Chain.Last(), true).GetLocation());
		LastAimLocal.Normalize();
		const FVector ActualEnd = Last.GetLocation() + Last.GetRotation().RotateVector(LastAimLocal) * Lengths.Last();
		return FVector::Distance(ActualEnd, Target);
	}

	FVector GetToeTipRest(int32 FootIndex)
	{
		// Blender Leg_*_Lower01 tail, (x,-y,z).
		static const FVector ToeTips[] = {
			FVector(215.563919, 314.084839, 7.405772),
			FVector(-215.563919, 314.084839, 7.405772),
			FVector(181.638138, -282.566925, 6.326938),
			FVector(-181.638138, -282.566925, 6.326938)};
		return ToeTips[FMath::Clamp(FootIndex, 0, 3)];
	}

	// Sign of the rest bend at Joint (Parent head -> Joint head -> Child head) around Joint's local X.
	// Rotating Joint by +Sign increases that bend, i.e. folds the zig-zag foot further.
	static double RestBendSign(
		const URigHierarchy* Hierarchy,
		const FRigElementKey& Parent,
		const FRigElementKey& Joint,
		const FRigElementKey& Child)
	{
		const FVector ParentHead = Hierarchy->GetGlobalTransform(Parent, true).GetLocation();
		const FTransform JointTransform = Hierarchy->GetGlobalTransform(Joint, true);
		const FVector ChildHead = Hierarchy->GetGlobalTransform(Child, true).GetLocation();
		const FVector Axis = JointTransform.GetRotation().RotateVector(LocalX).GetSafeNormal();
		const double Bend = SignedAngleAroundAxis(
			JointTransform.GetLocation() - ParentHead,
			ChildHead - JointTransform.GetLocation(),
			Axis);
		return Bend >= 0.0 ? 1.0 : -1.0;
	}
}

FRigUnit_MuleMechanism::FRigUnit_MuleMechanism()
	: bUseLocomotorTargets(true)
	, FootTargetFL(FTransform::Identity)
	, FootTargetFR(FTransform::Identity)
	, FootTargetBL(FTransform::Identity)
	, FootTargetBR(FTransform::Identity)
	, bTargetsAreFootTips(false)
	, FootFoldAngle(20.0)
	, AnkleCompressionAngle(8.0)
	, MaxShinCorrection(25.0)
	, bSolveBody(true)
	, bSolveLegs(true)
	, bSolveWires(true)
	, Iterations(24)
	, Precision(0.05)
	, MaxLegError(0.0)
	, MaxBodyLoopError(0.0)
	, MaxWireError(0.0)
	, bValid(false)
{
	FootFolds.Init(0.0, 4);
	ShinUprightWeights.Init(1.0, 4);
	AnkleCompressions.Init(0.0, 4);
}

FRigUnit_MuleMechanism_Execute()
{
	using namespace Ter::MuleRig;

	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	MaxLegError = 0.0;
	MaxBodyLoopError = 0.0;
	MaxWireError = 0.0;
	bValid = Hierarchy != nullptr;
	if (Hierarchy == nullptr)
	{
		return;
	}

	const FRigElementKey Body008 = Bone(TEXT("Body_008"));
	const FRigElementKey Root = Bone(TEXT("root"));
	const TArray<FName> RequiredBody = {
		TEXT("Body_003"), TEXT("Body_000"), TEXT("Body_010"), TEXT("Body_009"),
		TEXT("Body_006"), TEXT("Body_002"), TEXT("Body_001"), TEXT("Body_007"),
		TEXT("Body_004"), TEXT("brk_Body_005"), TEXT("Head")};
	bValid &= Has(Hierarchy, Body008) && Has(Hierarchy, Root);
	for (const FName Name : RequiredBody)
	{
		bValid &= Has(Hierarchy, Bone(Name));
	}
	if (!bValid)
	{
		return;
	}

	TMap<FName, double> InputX;
	for (const FName Name : {
		FName(TEXT("Body_006")), FName(TEXT("Body_002")), FName(TEXT("Body_001")),
		FName(TEXT("Body_007")), FName(TEXT("Head"))})
	{
		InputX.Add(Name, ExtractTwistAngle(Hierarchy, Bone(Name), LocalX));
	}

	static const TCHAR* Sides[] = {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")};
	static const TCHAR* FKHingeParts[] = {
		TEXT("Lower08"), TEXT("Lower05"), TEXT("Lower04"), TEXT("Lower03"),
		TEXT("Lower01"), TEXT("Lower12"), TEXT("Lower07")};
	TMap<FName, double> MidTwist;
	for (const TCHAR* Side : Sides)
	{
		const FName MidName = LegName(Side, TEXT("Mid"));
		const FRigElementKey MidKey = Bone(MidName);
		bValid &= Has(Hierarchy, MidKey);
		if (Has(Hierarchy, MidKey))
		{
			MidTwist.Add(MidName, ExtractTwistAngle(Hierarchy, MidKey, LocalY));
		}

		for (const TCHAR* Part : FKHingeParts)
		{
			const bool bBreaker = FCString::Strcmp(Part, TEXT("Lower03")) == 0 || FCString::Strcmp(Part, TEXT("Lower07")) == 0;
			const FName Name = bBreaker ? BreakerName(Side, Part) : LegName(Side, Part);
			const FRigElementKey Key = Bone(Name);
			bValid &= Has(Hierarchy, Key);
			if (Has(Hierarchy, Key))
			{
				InputX.Add(Name, ExtractTwistAngle(Hierarchy, Key, LocalX));
			}
		}
	}
	if (!bValid)
	{
		return;
	}

	if (bSolveBody)
	{
		for (const FName Name : {
			FName(TEXT("Body_006")), FName(TEXT("Body_002")), FName(TEXT("Body_001")), FName(TEXT("Body_007"))})
		{
			SetLocalAxisAngle(Hierarchy, Bone(Name), LocalX, InputX.FindRef(Name));
		}

		for (const FName Name : {
			FName(TEXT("Body_003")), FName(TEXT("Body_000")), FName(TEXT("Body_010")), FName(TEXT("Body_009")),
			FName(TEXT("Body_004"))})
		{
			SetLocalAxisAngle(Hierarchy, Bone(Name), LocalX, 0.0);
		}

		const FVector Body000Tail(0.0, 69.400002, 217.886002);
		const FVector Body001Tail(0.0, 69.400002, 217.886002);
		const FVector Body009Tail(0.0, -82.5, 253.686005);
		const FVector Body007Tail(0.0, -82.5, 253.686005);
		const FVector PinF = BoneTail(Hierarchy, Bone(TEXT("Body_001")), Body001Tail);
		const FVector PinD = BoneTail(Hierarchy, Bone(TEXT("Body_007")), Body007Tail);
		MaxBodyLoopError = FMath::Max(
			SolveTwoHingeLoop(Hierarchy, Bone(TEXT("Body_003")), Bone(TEXT("Body_000")), Body000Tail, PinF, Iterations, Precision),
			SolveTwoHingeLoop(Hierarchy, Bone(TEXT("Body_010")), Bone(TEXT("Body_009")), Body009Tail, PinD, Iterations, Precision));

		// Blender: brk_Body_005 (parent Body_008, rotation locked) has only Copy Location(Body_006 tail).
		// Keep its rest rotation offset relative to Body_008, then move it to Body_006 tail (= Body_002 head).
		const FRigElementKey Break005 = Bone(TEXT("brk_Body_005"));
		SetInitialLocal(Hierarchy, Break005);
		FTransform BreakTransform = Hierarchy->GetGlobalTransform(Break005, false);
		BreakTransform.SetLocation(Hierarchy->GetGlobalTransform(Bone(TEXT("Body_002")), false).GetLocation());
		Hierarchy->SetGlobalTransform(Break005, BreakTransform, false, true);

		const FRigElementKey HeadControl = Control(TEXT("CTRL_Head"));
		FTransform HeadTransform = Hierarchy->GetGlobalTransform(Bone(TEXT("Head")), false);
		if (Has(Hierarchy, HeadControl))
		{
			const double HeadPitch = ExtractTwistAngle(Hierarchy, HeadControl, LocalX);
			SetLocalAxisAngle(Hierarchy, HeadControl, LocalX, HeadPitch);
			HeadTransform.SetRotation(Hierarchy->GetGlobalTransform(HeadControl, false).GetRotation());
		}
		else
		{
			const FTransform InitialHeadLocal = Hierarchy->GetLocalTransform(Bone(TEXT("Head")), true);
			const FQuat LocalRotation = InitialHeadLocal.GetRotation() * FQuat(LocalX, InputX.FindRef(TEXT("Head")));
			const FTransform Parent = Hierarchy->GetGlobalTransform(Bone(TEXT("brk_Body_005")), false);
			HeadTransform.SetRotation((Parent.GetRotation() * LocalRotation).GetNormalized());
		}
		Hierarchy->SetGlobalTransform(Bone(TEXT("Head")), HeadTransform, false, true);

		const FVector Head4Pin(0.0, -37.450001, 378.585999); // Blender MCH_head4_pin head, (x,-y,z)
		const FVector CurrentHead4Pin = CurrentRestPoint(Hierarchy, Bone(TEXT("Head")), Head4Pin);
		AimHingeFromRest(Hierarchy, Bone(TEXT("Body_004")), CurrentHead4Pin, Head4Pin);
	}

	if (bSolveWires)
	{
		const struct FWireSpec
		{
			const TCHAR* Prefix;
			int32 LastIndex;
			FVector InitialTarget;
		} WireSpecs[] = {
			{TEXT("Wire010"), 5, FVector(85.404587, -93.041565, 301.402069)},
			{TEXT("Wire010_R"), 5, FVector(-85.404587, -93.041565, 301.402069)},
			{TEXT("Wire011"), 6, FVector(84.952263, -87.202850, 316.234283)},
			{TEXT("Wire011_R"), 6, FVector(-84.952263, -87.202850, 316.234283)},
		};

		for (int32 SpecIndex = 0; SpecIndex < UE_ARRAY_COUNT(WireSpecs); ++SpecIndex)
		{
			const bool bRight = FCString::Strstr(WireSpecs[SpecIndex].Prefix, TEXT("_R")) != nullptr;
			const TCHAR* Base = SpecIndex < 2 ? TEXT("Wire010") : TEXT("Wire011");
			TArray<FRigElementKey> Chain;
			for (int32 BoneIndex = 0; BoneIndex <= WireSpecs[SpecIndex].LastIndex; ++BoneIndex)
			{
				const FName Name(*FString::Printf(TEXT("%s_%02d_%s"), Base, BoneIndex, bRight ? TEXT("R") : TEXT("L")));
				const FRigElementKey Key = Bone(Name);
				bValid &= Has(Hierarchy, Key);
				Chain.Add(Key);
			}
			if (bValid)
			{
				MaxWireError = FMath::Max(
					MaxWireError,
					SolveWire(Hierarchy, Chain, WireSpecs[SpecIndex].InitialTarget, Body008, Iterations, Precision));
			}
		}
	}

	if (bSolveLegs)
	{
		const FTransform InputTargets[] = {FootTargetFL, FootTargetFR, FootTargetBL, FootTargetBR};
		const FVector Tgt06Rest[] = {
			FVector(219.461334, 327.262360, 127.621788),
			FVector(-219.461334, 327.262360, 127.621788),
			FVector(198.511246, -329.363708, 116.626938),
			FVector(-198.511246, -329.363708, 116.626938)};

		for (int32 SideIndex = 0; SideIndex < UE_ARRAY_COUNT(Sides); ++SideIndex)
		{
			const TCHAR* Side = Sides[SideIndex];
			const FRigElementKey Upper = Bone(LegName(Side, TEXT("Upper")));
			const FRigElementKey Mid = Bone(LegName(Side, TEXT("Mid")));
			const FRigElementKey Lower00 = Bone(LegName(Side, TEXT("Lower00")));
			const FRigElementKey Lower08 = Bone(LegName(Side, TEXT("Lower08")));
			bValid &= Has(Hierarchy, Upper) && Has(Hierarchy, Mid) && Has(Hierarchy, Lower00) && Has(Hierarchy, Lower08);
			if (!bValid)
			{
				return;
			}

			SetLocalAxisAngle(Hierarchy, Mid, LocalY, MidTwist.FindRef(Mid.Name));
			SetLocalAxisAngle(Hierarchy, Lower00, LocalX, 0.0);

			const FName FootControlName(*FString::Printf(TEXT("CTRL_Foot_%s"), Side));
			const FRigElementKey FootControl = Control(FootControlName);
			FTransform TargetTransform = Has(Hierarchy, FootControl)
				? Hierarchy->GetGlobalTransform(FootControl, false)
				: Hierarchy->GetGlobalTransform(Lower08, true);
			if (bTargetsAreFootTips && Has(Hierarchy, FootControl))
			{
				// CTRL_Foot_* rests at the ankle; it carries the toe tip at its rest offset.
				TargetTransform.SetLocation(CurrentRestPoint(Hierarchy, FootControl, GetToeTipRest(SideIndex)));
			}
			if (bUseLocomotorTargets)
			{
				TargetTransform = InputTargets[SideIndex];
				if (Has(Hierarchy, FootControl))
				{
					Hierarchy->SetGlobalTransform(FootControl, TargetTransform, false, true);
				}
			}

			const bool bLeftLimit = SideIndex == 0 || SideIndex == 2;
			// Blender Limit Rotation (LOCAL X): FL/BL [-9, +20] deg, FR/BR [-20, +9] deg.
			// The FBX -> UE conversion mirrors Y, which flips the sign of local-X angles.
			const double Lower08Min = FMath::DegreesToRadians(bLeftLimit ? -20.0 : -9.0);
			const double Lower08Max = FMath::DegreesToRadians(bLeftLimit ? 9.0 : 20.0);

			const FRigElementKey Lower05 = Bone(LegName(Side, TEXT("Lower05")));
			const FRigElementKey Lower04Hinge = Bone(LegName(Side, TEXT("Lower04")));
			const FRigElementKey Lower03 = Bone(BreakerName(Side, TEXT("Lower03")));
			const FRigElementKey Lower01 = Bone(LegName(Side, TEXT("Lower01")));
			double Angle08 = InputX.FindRef(Lower08.Name);
			double Angle05 = InputX.FindRef(Lower05.Name);
			double Angle04 = InputX.FindRef(Lower04Hinge.Name);
			double Angle03 = InputX.FindRef(Lower03.Name);
			const double Angle01 = InputX.FindRef(Lower01.Name);
			auto ApplyFootAngles = [&]()
			{
				SetLocalAxisAngle(Hierarchy, Lower08, LocalX, FMath::Clamp(Angle08, Lower08Min, Lower08Max));
				SetLocalAxisAngle(Hierarchy, Lower05, LocalX, Angle05);
				SetLocalAxisAngle(Hierarchy, Lower04Hinge, LocalX, Angle04);
				SetLocalAxisAngle(Hierarchy, Lower03, LocalX, Angle03);
				SetLocalAxisAngle(Hierarchy, Lower01, LocalX, Angle01);
			};

			if (!bTargetsAreFootTips)
			{
				ApplyFootAngles();
				MaxLegError = FMath::Max(
					MaxLegError,
					SolveLeg(Hierarchy, Upper, Lower00, Lower08, TargetTransform.GetLocation(), Iterations, Precision));
			}
			else
			{
				const double Fold = FootFolds.IsValidIndex(SideIndex) ? FMath::Clamp(FootFolds[SideIndex], -1.0, 1.0) : 0.0;
				const double Upright = ShinUprightWeights.IsValidIndex(SideIndex)
					? FMath::Clamp(ShinUprightWeights[SideIndex], 0.0, 1.0)
					: 1.0;
				const double Compression = AnkleCompressions.IsValidIndex(SideIndex)
					? FMath::Clamp(AnkleCompressions[SideIndex], 0.0, 1.0)
					: 0.0;

				// (a) Foot shape. Lower04 folds by the full angle, Lower05/brk_Lower03 by half each,
				// so their alternating bends roughly cancel and the fold changes shape, not shin direction.
				const double FoldRadians = FMath::DegreesToRadians(FootFoldAngle) * Fold;
				Angle05 += RestBendSign(Hierarchy, Lower08, Lower05, Lower04Hinge) * 0.5 * FoldRadians;
				Angle04 += RestBendSign(Hierarchy, Lower05, Lower04Hinge, Lower03) * FoldRadians;
				Angle03 += RestBendSign(Hierarchy, Lower04Hinge, Lower03, Lower01) * 0.5 * FoldRadians;
				const double Base08 = Angle08
					+ RestBendSign(Hierarchy, Lower00, Lower08, Lower05)
					* FMath::DegreesToRadians(AnkleCompressionAngle) * Compression;
				const double Base03 = Angle03;

				const FVector ToeTarget = TargetTransform.GetLocation();
				const FVector ToeRest = GetToeTipRest(SideIndex);
				const FVector ShinRest =
					Hierarchy->GetGlobalTransform(Lower01, true).GetLocation()
					- Hierarchy->GetGlobalTransform(Lower03, true).GetLocation();

				// Upright shin correction: ShinCorrection converges to the full rotation that restores the
				// rest shin direction; Upright scales what is applied. Lower08 takes half of it (within its
				// limit), brk_Lower03 the rest up to MaxShinCorrection; anything left tilts the shin.
				constexpr int32 FootTipPasses = 4;
				constexpr double AnkleUprightShare = 0.5;
				const double MaxShin03 = FMath::DegreesToRadians(MaxShinCorrection);
				double ShinCorrection = 0.0;
				for (int32 Pass = 0; Pass < FootTipPasses; ++Pass)
				{
					const double Applied = Upright * ShinCorrection;
					Angle08 = FMath::Clamp(Base08 + AnkleUprightShare * Applied, Lower08Min, Lower08Max);
					Angle03 = Base03 + FMath::Clamp(Applied - (Angle08 - Base08), -MaxShin03, MaxShin03);
					ApplyFootAngles();

					// (b, c) leg solve with the posed foot carried along: the toe tip is the CCD effector.
					SolveLegToPoint(Hierarchy, Upper, Lower00, Lower01, ToeRest, ToeTarget, Iterations, Precision);

					if (Upright <= 0.0 || Pass + 1 == FootTipPasses)
					{
						continue;
					}
					const FTransform Shin = Hierarchy->GetGlobalTransform(Lower03, false);
					const FVector ShinAxis = Shin.GetRotation().RotateVector(LocalX).GetSafeNormal();
					// Only the correction actually applied contributes, so a capped brk_Lower03 does not wind up.
					const double AppliedActual = (Angle08 - Base08) + (Angle03 - Base03);
					ShinCorrection = AppliedActual + SignedAngleAroundAxis(
						Hierarchy->GetGlobalTransform(Lower01, false).GetLocation() - Shin.GetLocation(),
						ShinRest,
						ShinAxis);
				}
				MaxLegError = FMath::Max(
					MaxLegError,
					FVector::Distance(CurrentRestPoint(Hierarchy, Lower01, ToeRest), ToeTarget));
			}

			const FName Lower12Name = LegName(Side, TEXT("Lower12"));
			SetLocalAxisAngle(Hierarchy, Bone(Lower12Name), LocalX, InputX.FindRef(Lower12Name));

			const FRigElementKey Lower02 = Bone(LegName(Side, TEXT("Lower02")));
			const FRigElementKey Lower13 = Bone(LegName(Side, TEXT("Lower13")));
			const FRigElementKey Lower06 = Bone(LegName(Side, TEXT("Lower06")));
			const FRigElementKey Lower15 = Bone(LegName(Side, TEXT("Lower15")));
			const FRigElementKey Lower11 = Bone(LegName(Side, TEXT("Lower11")));
			const FRigElementKey Lower09 = Bone(LegName(Side, TEXT("Lower09")));
			const FRigElementKey Lower10 = Bone(LegName(Side, TEXT("Lower10")));
			const FRigElementKey Lower14 = Bone(LegName(Side, TEXT("Lower14")));
			const FRigElementKey Lower04 = Bone(LegName(Side, TEXT("Lower04")));
			const FRigElementKey Rail = Bone(FName(*FString::Printf(TEXT("MCH_10_rail_%s"), Side)));
			for (const FRigElementKey& Key : {Lower02, Lower13, Lower06, Lower15, Lower11, Lower09, Lower10, Lower14, Rail})
			{
				bValid &= Has(Hierarchy, Key);
			}
			if (!bValid)
			{
				return;
			}

			SetInitialLocal(Hierarchy, Lower02);
			SetInitialLocal(Hierarchy, Lower13);
			SetInitialLocal(Hierarchy, Lower06);
			SetInitialLocal(Hierarchy, Lower15);
			SetInitialLocal(Hierarchy, Lower11);
			SetInitialLocal(Hierarchy, Lower09);
			SetInitialLocal(Hierarchy, Rail);
			SetInitialLocal(Hierarchy, Lower10);
			SetInitialLocal(Hierarchy, Lower14);

			const FVector Pin02 = Hierarchy->GetGlobalTransform(Lower02, false).GetLocation();
			const FVector Pin13 = Hierarchy->GetGlobalTransform(Lower13, false).GetLocation();
			AimHingeFromRest(
				Hierarchy,
				Lower02,
				Pin13,
				Hierarchy->GetGlobalTransform(Lower13, true).GetLocation());
			AimHingeFromRest(
				Hierarchy,
				Lower13,
				Pin02,
				Hierarchy->GetGlobalTransform(Lower02, true).GetLocation());

			const FVector Tgt06 = CurrentRestPoint(Hierarchy, Lower04, Tgt06Rest[SideIndex]);
			AimHingeFromRest(Hierarchy, Lower06, Tgt06, Tgt06Rest[SideIndex]);

			const FVector Pin11 = Hierarchy->GetGlobalTransform(Bone(Lower12Name), false).GetLocation();
			AimHingeFromRest(
				Hierarchy,
				Lower15,
				Pin11,
				Hierarchy->GetGlobalTransform(Bone(Lower12Name), true).GetLocation());

			FTransform Lower11Transform = Hierarchy->GetGlobalTransform(Lower11, false);
			const FTransform Lower15Transform = Hierarchy->GetGlobalTransform(Lower15, false);
			const FQuat Lower11FollowOffset =
				Hierarchy->GetGlobalTransform(Lower15, true).GetRotation().Inverse()
				* Hierarchy->GetGlobalTransform(Lower11, true).GetRotation();
			Lower11Transform.SetLocation(Pin11);
			Lower11Transform.SetRotation(
				(Lower15Transform.GetRotation() * Lower11FollowOffset).GetNormalized());
			Hierarchy->SetGlobalTransform(Lower11, Lower11Transform, false, true);

			const FVector Pin09 = Hierarchy->GetGlobalTransform(Lower09, false).GetLocation();
			const FTransform RailInitial = Hierarchy->GetGlobalTransform(Rail, true);
			const FTransform RailCurrent = Hierarchy->GetGlobalTransform(Rail, false);
			const FVector RailInitialEnd = Hierarchy->GetGlobalTransform(Lower10, true).GetLocation();
			const FVector RailCurrentEnd = RailCurrent.TransformPosition(RailInitial.InverseTransformPosition(RailInitialEnd));
			const FVector RailAxis = (RailCurrentEnd - RailCurrent.GetLocation()).GetSafeNormal();
			const double RailLength = FVector::Distance(RailCurrent.GetLocation(), RailCurrentEnd);
			const FVector SliderPosition = SolveSlider(
				RailCurrent.GetLocation(), RailAxis, RailLength, Pin09, 34.6);

			FTransform Lower10Local = Hierarchy->GetLocalTransform(Lower10, true);
			Lower10Local.SetLocation(RailCurrent.InverseTransformPosition(SliderPosition));
			Hierarchy->SetLocalTransform(Lower10, Lower10Local, false, true);
			SetInitialLocal(Hierarchy, Lower14);
			AimHingeFromRest(Hierarchy, Lower09, SliderPosition, RailInitialEnd);

			const FName Lower07Name = BreakerName(Side, TEXT("Lower07"));
			SetLocalAxisAngle(Hierarchy, Bone(Lower07Name), LocalX, InputX.FindRef(Lower07Name));
		}
	}
}

