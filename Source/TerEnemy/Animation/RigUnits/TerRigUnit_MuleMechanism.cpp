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

	static FName LegName(const TCHAR* Side, const TCHAR* Part)
	{
		return FName(*FString::Printf(TEXT("Leg_%s_%s"), Side, Part));
	}

	static FName BreakerName(const TCHAR* Side, const TCHAR* Part)
	{
		return FName(*FString::Printf(TEXT("brk_Leg_%s_%s"), Side, Part));
	}

	// The helpers below address hierarchy elements by index (resolved once per topology change) so the
	// solver loops do not hash element keys on every transform read/write.

	static double ExtractTwistAngle(
		const URigHierarchy* Hierarchy,
		const int32 Element,
		const FVector& Axis)
	{
		const FQuat Initial = Hierarchy->GetLocalTransformByIndex(Element, true).GetRotation().GetNormalized();
		const FQuat Current = Hierarchy->GetLocalTransformByIndex(Element, false).GetRotation().GetNormalized();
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
		const int32 Element,
		const FVector& Axis,
		double Angle,
		bool bAffectChildren = true)
	{
		FTransform Local = Hierarchy->GetLocalTransformByIndex(Element, true);
		const FQuat Rotation = Local.GetRotation().GetNormalized() * FQuat(Axis, Angle);
		Local.SetRotation(Rotation.GetNormalized());
		Hierarchy->SetLocalTransformByIndex(Element, Local, false, bAffectChildren);
	}

	// A gravity pendulum follows the real joint anchor, so walking, turning and hit recoil excite it.
	// This runs only for the broken FR leg, with at most 12 small steps per hinge and no allocations.
	static void UpdateLooseHinge(URigHierarchy* Hierarchy, const int32 Element, const FVector& RestCenter,
		const FVector& RestEnd, const double FloorZ, const FTransform& ToWorld, const double DeltaTime,
		const double InitialAngle, FTerMuleLooseHingeState& State)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransformByIndex(Element, true);
		const FVector LocalCenter = Initial.InverseTransformPosition(RestCenter);
		const FVector LocalEnd = Initial.InverseTransformPosition(RestEnd);
		const FTransform Current = Hierarchy->GetGlobalTransformByIndex(Element, false);
		const FTransform World = Current * ToWorld;
		const FVector Anchor = World.GetLocation();
		if (!State.bInitialized)
		{
			State.Angle = InitialAngle;
			State.Speed = 0.0;
			State.PreviousAnchor = Anchor;
			State.PreviousVelocity = FVector::ZeroVector;
			State.bInitialized = true;
		}
		if (DeltaTime <= UE_DOUBLE_SMALL_NUMBER)
		{
			SetLocalAxisAngle(Hierarchy, Element, LocalX, State.Angle);
			return;
		}
		const FVector Delta = Anchor - State.PreviousAnchor;
		const FVector Velocity = Delta / DeltaTime;
		const FVector Acceleration = Delta.SizeSquared() < FMath::Square(150.0)
			? ((Velocity - State.PreviousVelocity) / DeltaTime).GetClampedToMaxSize(3500.0) : FVector::ZeroVector;
		State.PreviousAnchor = Anchor;
		State.PreviousVelocity = Delta.SizeSquared() < FMath::Square(150.0) ? Velocity : FVector::ZeroVector;
		const FVector Force = FVector(0, 0, -980) - Acceleration;
		// Current was reset to the rest local angle; this is the hinge's zero-angle frame.
		const FVector Axis = World.TransformVectorNoScale(LocalX).GetSafeNormal();
		const FVector End = World.TransformVectorNoScale(LocalEnd);
		const double ConstantZ = Axis.Z * FVector::DotProduct(Axis, End);
		const double CosZ = End.Z - ConstantZ;
		const double SinZ = FVector::CrossProduct(Axis, End).Z;
		const double HeightRange = FMath::Sqrt(CosZ * CosZ + SinZ * SinZ);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime * 120.0), 1, 12);
		const double Step = DeltaTime / Steps;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			const FVector Lever = World.TransformVectorNoScale(FQuat(LocalX, State.Angle).RotateVector(LocalCenter));
			const double Inertia = FMath::Max(FVector::VectorPlaneProject(Lever, Axis).SizeSquared(), 25.0);
			const double Torque = FVector::DotProduct(FVector::CrossProduct(Lever, Force), Axis) / Inertia;
			State.Speed = FMath::Clamp((State.Speed + Torque * Step) * FMath::Exp(-1.8 * Step), -8.0, 8.0);
			State.Angle += State.Speed * Step;
			const double Limit = FMath::DegreesToRadians(160.0);
			if (FMath::Abs(State.Angle) > Limit)
			{
				State.Angle = FMath::Clamp(State.Angle, -Limit, Limit);
				State.Speed *= -0.15;
			}
			// Use the gait's existing support plane; no duplicate ground traces in the rig.
			// Project onto the closest legal hinge angle when the end of a loose part touches it.
			if (HeightRange > UE_DOUBLE_SMALL_NUMBER
				&& Anchor.Z + ConstantZ + CosZ * FMath::Cos(State.Angle) + SinZ * FMath::Sin(State.Angle) < FloorZ)
			{
				const double CenterAngle = FMath::Atan2(SinZ, CosZ);
				const double HalfWidth = FMath::Acos(FMath::Clamp((FloorZ - Anchor.Z - ConstantZ) / HeightRange, -1.0, 1.0));
				const double Offset = FMath::UnwindRadians(State.Angle - CenterAngle);
				const double ContactAngle = CenterAngle + FMath::Clamp(Offset, -HalfWidth, HalfWidth);
				State.Angle += FMath::UnwindRadians(ContactAngle - State.Angle);
				State.Speed *= -0.1;
			}
		}
		SetLocalAxisAngle(Hierarchy, Element, LocalX, State.Angle);
	}

	static void SetInitialLocal(
		URigHierarchy* Hierarchy,
		const int32 Element,
		bool bAffectChildren = true)
	{
		Hierarchy->SetLocalTransformByIndex(Element, Hierarchy->GetLocalTransformByIndex(Element, true), false, bAffectChildren);
	}

	static FVector CurrentRestPoint(
		const URigHierarchy* Hierarchy,
		const int32 Driver,
		const FVector& InitialGlobalPoint)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransformByIndex(Driver, true);
		const FTransform Current = Hierarchy->GetGlobalTransformByIndex(Driver, false);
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
		const int32 Joint,
		const FVector& Effector,
		const FVector& Target)
	{
		FTransform JointTransform = Hierarchy->GetGlobalTransformByIndex(Joint, false);
		const FVector Origin = JointTransform.GetLocation();
		const FVector Axis = JointTransform.GetRotation().RotateVector(LocalX).GetSafeNormal();
		const double Angle = SignedAngleAroundAxis(Effector - Origin, Target - Origin, Axis);
		if (FMath::Abs(Angle) <= UE_DOUBLE_SMALL_NUMBER)
		{
			return;
		}
		JointTransform.SetRotation((FQuat(Axis, Angle) * JointTransform.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransformByIndex(Joint, JointTransform, false, true);
	}

	static void RotateBallTowardsPoint(
		URigHierarchy* Hierarchy,
		const int32 Joint,
		const FVector& Effector,
		const FVector& Target)
	{
		FTransform JointTransform = Hierarchy->GetGlobalTransformByIndex(Joint, false);
		FVector ToEffector = Effector - JointTransform.GetLocation();
		FVector ToTarget = Target - JointTransform.GetLocation();
		if (!ToEffector.Normalize() || !ToTarget.Normalize())
		{
			return;
		}
		const FQuat Delta = FQuat::FindBetweenNormals(ToEffector, ToTarget);
		JointTransform.SetRotation((Delta * JointTransform.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransformByIndex(Joint, JointTransform, false, true);
	}

	// Twist the solved chain about hip-to-contact, preserving contact and hinge angles.
	// Select the nearest attainable branch with the remaining shin 75 degrees below horizontal.
	static void StandStumpUpright(URigHierarchy* Hierarchy, const int32 Upper, const int32 Knee,
		const int32 Ankle, const FVector& ContactRest, const FVector& Up, const double Alpha)
	{
		FTransform Hip = Hierarchy->GetGlobalTransformByIndex(Upper, false);
		const FVector Contact = CurrentRestPoint(Hierarchy, Ankle, ContactRest);
		const FVector Axis = (Contact - Hip.GetLocation()).GetSafeNormal();
		const FVector Shin = Hierarchy->GetGlobalTransformByIndex(Ankle, false).GetLocation()
			- Hierarchy->GetGlobalTransformByIndex(Knee, false).GetLocation();
		const FVector Perpendicular = Shin - Axis * FVector::DotProduct(Shin, Axis);
		const FVector UpPlane = Up - Axis * FVector::DotProduct(Up, Axis);
		const double Radius = Perpendicular.Size();
		const double UpLength = UpPlane.Size();
		if (Radius < UE_DOUBLE_SMALL_NUMBER || UpLength < UE_DOUBLE_SMALL_NUMBER) return;
		const FVector U = UpPlane / UpLength;
		const FVector V = FVector::CrossProduct(Axis, U);
		const double DesiredZ = -FMath::Sin(FMath::DegreesToRadians(75.0)) * Shin.Size();
		const double Cosine = FMath::Clamp((DesiredZ - FVector::DotProduct(Shin, Axis)
			* FVector::DotProduct(Axis, Up)) / (Radius * UpLength), -1.0, 1.0);
		const double Sign = FVector::DotProduct(Perpendicular, V) >= 0.0 ? 1.0 : -1.0;
		const FVector Desired = Radius * (U * Cosine + V * Sign * FMath::Sqrt(1.0 - Cosine * Cosine));
		const double Angle = SignedAngleAroundAxis(Perpendicular, Desired, Axis);
		Hip.SetRotation((FQuat(Axis, Angle * FMath::Clamp(Alpha, 0.0, 1.0)) * Hip.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransformByIndex(Upper, Hip, false, true);
	}

	static FVector BoneTail(
		const URigHierarchy* Hierarchy,
		const int32 BoneElement,
		const FVector& InitialTail)
	{
		return CurrentRestPoint(Hierarchy, BoneElement, InitialTail);
	}

	static double SolveTwoHingeLoop(
		URigHierarchy* Hierarchy,
		const int32 JointA,
		const int32 JointB,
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
		const int32 Upper,
		const int32 Lower00,
		const int32 Lower08,
		const FVector& Target,
		int32 Iterations,
		double Precision)
	{
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			FVector Effector = Hierarchy->GetGlobalTransformByIndex(Lower08, false).GetLocation();
			if (FVector::DistSquared(Effector, Target) <= FMath::Square(Precision))
			{
				break;
			}
			RotateHingeTowardsPoint(Hierarchy, Lower00, Effector, Target);
			Effector = Hierarchy->GetGlobalTransformByIndex(Lower08, false).GetLocation();
			RotateBallTowardsPoint(Hierarchy, Upper, Effector, Target);
		}
		return FVector::Distance(Hierarchy->GetGlobalTransformByIndex(Lower08, false).GetLocation(), Target);
	}

	// Same CCD as SolveLeg, but the effector is a point carried by EffectorBone (e.g. the toe tip),
	// so every step directly reduces the toe error instead of chasing a derived ankle target.
	// The ball-and-hinge CCD usually plateaus a few millimetres short of Precision (measured: the
	// iteration cap was hit on 99% of calls), so after StallMinIterations it also stops once a step no
	// longer shortens the distance by ~0.025%. The minimum keeps the redundant ball twist settling to
	// the same branch from frame to frame; stopping earlier made legs wobble at touchdown.
	static double SolveLegToPoint(
		URigHierarchy* Hierarchy,
		const int32 Upper,
		const int32 Lower00,
		const int32 EffectorBone,
		const FVector& EffectorRest,
		const FVector& Target,
		int32 Iterations,
		double Precision)
	{
		constexpr int32 StallMinIterations = 8;
		constexpr double StallDistSquaredRatio = 0.9995;
		double PreviousDistSquared = TNumericLimits<double>::Max();
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			FVector Effector = CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest);
			const double DistSquared = FVector::DistSquared(Effector, Target);
			const bool bStalled = Iteration >= StallMinIterations && DistSquared > PreviousDistSquared * StallDistSquaredRatio;
			if (DistSquared <= FMath::Square(Precision) || bStalled)
			{
				break;
			}
			PreviousDistSquared = DistSquared;
			RotateHingeTowardsPoint(Hierarchy, Lower00, Effector, Target);
			Effector = CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest);
			RotateBallTowardsPoint(Hierarchy, Upper, Effector, Target);
		}
		return FVector::Distance(CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest), Target);
	}

	static void AimHingeFromRest(
		URigHierarchy* Hierarchy,
		const int32 BoneElement,
		const FVector& CurrentTarget,
		const FVector& InitialTarget)
	{
		const FTransform Initial = Hierarchy->GetGlobalTransformByIndex(BoneElement, true);
		FVector AimLocal = Initial.GetRotation().UnrotateVector(InitialTarget - Initial.GetLocation());
		if (!AimLocal.Normalize())
		{
			return;
		}

		FTransform Current = Hierarchy->GetGlobalTransformByIndex(BoneElement, false);
		const FVector Axis = Current.GetRotation().RotateVector(LocalX).GetSafeNormal();
		const FVector CurrentAim = Current.GetRotation().RotateVector(AimLocal);
		const double Angle = SignedAngleAroundAxis(CurrentAim, CurrentTarget - Current.GetLocation(), Axis);
		Current.SetRotation((FQuat(Axis, Angle) * Current.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransformByIndex(BoneElement, Current, false, true);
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
		const TConstArrayView<int32> Chain,
		const FVector& InitialTarget,
		const int32 TargetSpace,
		int32 Iterations,
		double Precision)
	{
		if (Chain.IsEmpty())
		{
			return 0.0;
		}

		const FVector Target = CurrentRestPoint(Hierarchy, TargetSpace, InitialTarget);
		const int32 BoneCount = Chain.Num();
		TArray<FVector, TInlineAllocator<8>> Positions;
		Positions.SetNum(BoneCount + 1);
		TArray<double, TInlineAllocator<8>> Lengths;
		Lengths.SetNum(BoneCount);

		for (int32 Index = 0; Index < BoneCount; ++Index)
		{
			Positions[Index] = Hierarchy->GetGlobalTransformByIndex(Chain[Index], false).GetLocation();
			const FVector InitialStart = Hierarchy->GetGlobalTransformByIndex(Chain[Index], true).GetLocation();
			const FVector InitialEnd = Index + 1 < BoneCount
				? Hierarchy->GetGlobalTransformByIndex(Chain[Index + 1], true).GetLocation()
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
			const FTransform Initial = Hierarchy->GetGlobalTransformByIndex(Chain[Index], true);
			const FVector InitialEnd = Index + 1 < BoneCount
				? Hierarchy->GetGlobalTransformByIndex(Chain[Index + 1], true).GetLocation()
				: InitialTarget;
			FVector AimLocal = Initial.GetRotation().UnrotateVector(InitialEnd - Initial.GetLocation());
			AimLocal.Normalize();

			FTransform Current = Hierarchy->GetGlobalTransformByIndex(Chain[Index], false);
			const FVector CurrentAim = Current.GetRotation().RotateVector(AimLocal).GetSafeNormal();
			const FVector DesiredAim = (Positions[Index + 1] - Positions[Index]).GetSafeNormal();
			const FQuat Delta = FQuat::FindBetweenNormals(CurrentAim, DesiredAim);
			Current.SetLocation(Positions[Index]);
			Current.SetRotation((Delta * Current.GetRotation()).GetNormalized());
			Hierarchy->SetGlobalTransformByIndex(Chain[Index], Current, false, false);
		}

		const FTransform Last = Hierarchy->GetGlobalTransformByIndex(Chain.Last(), false);
		FVector LastAimLocal = Hierarchy->GetGlobalTransformByIndex(Chain.Last(), true).GetRotation().UnrotateVector(
			InitialTarget - Hierarchy->GetGlobalTransformByIndex(Chain.Last(), true).GetLocation());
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

	FVector GetStompToeTip(const int32 FrontFootIndex)
	{
		FVector Tip = GetToeTipRest(FrontFootIndex);
		Tip.X *= 0.38;
		Tip.Y += 22.0;
		return Tip;
	}

	FVector GetStumpContactRest(int32 FootIndex)
	{
		static const FVector Contacts[] = {
			FVector(209.071271, 298.952489, 140.081558),
			FVector(-209.071146, 298.952442, 140.081412),
			FVector(190.047677, -305.926814, 137.694001),
			FVector(-190.047647, -305.926715, 137.694135)};
		return Contacts[FMath::Clamp(FootIndex, 0, 3)];
	}

	// Sign of the rest bend at Joint (Parent head -> Joint head -> Child head) around Joint's local X.
	// Rotating Joint by +Sign increases that bend, i.e. folds the zig-zag foot further.
	static double RestBendSign(
		const URigHierarchy* Hierarchy,
		const int32 Parent,
		const int32 Joint,
		const int32 Child)
	{
		const FVector ParentHead = Hierarchy->GetGlobalTransformByIndex(Parent, true).GetLocation();
		const FTransform JointTransform = Hierarchy->GetGlobalTransformByIndex(Joint, true);
		const FVector ChildHead = Hierarchy->GetGlobalTransformByIndex(Child, true).GetLocation();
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

namespace Ter::MuleRig
{
	constexpr int32 LegCount = 4;
	constexpr int32 WireCount = 4;

	// Fixed slot layout of FRigUnit_MuleMechanism::ElementIndices: body slots, then LegSlotCount slots per
	// leg (FL, FR, BL, BR), then the wire bones (Wire010 L/R _00.._05, Wire011 L/R _00.._06).
	enum EBodySlot : int32
	{
		Body008, Root, Body000, Body001, Body002, Body003, Body004, Body006, Body007, Body009, Body010,
		Break005, Head, HeadControl, BodySlotCount
	};
	// Lower08..Lower07 are the FK hinges whose input angle is read before solving (brk_ bones for
	// Lower03/Lower07), kept contiguous so they can be walked as a range.
	enum ELegSlot : int32
	{
		Upper, Mid, Lower00,
		Lower08, Lower05, Lower04, Lower03, Lower01, Lower12, Lower07,
		Lower02, Lower13, Lower06, Lower15, Lower11, Lower09, Lower10, Lower14, Rail, FootControl,
		LegSlotCount
	};
	constexpr int32 FirstHinge = Lower08;
	constexpr int32 HingeCount = Lower07 - Lower08 + 1;
	constexpr int32 WireFirstBone[WireCount] = {0, 6, 12, 19};
	constexpr int32 WireBoneCount[WireCount] = {6, 6, 7, 7};
	constexpr int32 LegSlotsStart = BodySlotCount;
	constexpr int32 WireSlotsStart = LegSlotsStart + LegCount * LegSlotCount;
	constexpr int32 ElementSlotCount = WireSlotsStart + 26;

	// Body bones whose input local-X angle is preserved (Head is used when CTRL_Head is missing).
	constexpr EBodySlot BodyInputs[] = {Body006, Body002, Body001, Body007, Head};
	enum EBodyInput : int32 { Input006, Input002, Input001, Input007, InputHead, BodyInputCount };

	// The imported rig's element names never change, so the keys are built once, in slot order.
	static const TArray<FRigElementKey>& MechanismKeys()
	{
		static const TArray<FRigElementKey> Keys = []()
		{
			TArray<FRigElementKey> K;
			K.SetNum(ElementSlotCount);
			K[Body008] = Bone(TEXT("Body_008"));
			K[Root] = Bone(TEXT("root"));
			K[Body000] = Bone(TEXT("Body_000"));
			K[Body001] = Bone(TEXT("Body_001"));
			K[Body002] = Bone(TEXT("Body_002"));
			K[Body003] = Bone(TEXT("Body_003"));
			K[Body004] = Bone(TEXT("Body_004"));
			K[Body006] = Bone(TEXT("Body_006"));
			K[Body007] = Bone(TEXT("Body_007"));
			K[Body009] = Bone(TEXT("Body_009"));
			K[Body010] = Bone(TEXT("Body_010"));
			K[Break005] = Bone(TEXT("brk_Body_005"));
			K[Head] = Bone(TEXT("Head"));
			K[HeadControl] = Control(TEXT("CTRL_Head"));

			static const TCHAR* Sides[] = {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")};
			static const TCHAR* Parts[LegSlotCount] = {
				TEXT("Upper"), TEXT("Mid"), TEXT("Lower00"),
				TEXT("Lower08"), TEXT("Lower05"), TEXT("Lower04"), TEXT("Lower03"), TEXT("Lower01"), TEXT("Lower12"), TEXT("Lower07"),
				TEXT("Lower02"), TEXT("Lower13"), TEXT("Lower06"), TEXT("Lower15"), TEXT("Lower11"), TEXT("Lower09"), TEXT("Lower10"),
				TEXT("Lower14"), nullptr, nullptr};
			for (int32 SideIndex = 0; SideIndex < LegCount; ++SideIndex)
			{
				const TCHAR* Side = Sides[SideIndex];
				FRigElementKey* Leg = &K[LegSlotsStart + SideIndex * LegSlotCount];
				for (int32 Slot = 0; Slot < Rail; ++Slot)
				{
					const bool bBreaker = Slot == Lower03 || Slot == Lower07;
					Leg[Slot] = Bone(bBreaker ? BreakerName(Side, Parts[Slot]) : LegName(Side, Parts[Slot]));
				}
				Leg[Rail] = Bone(FName(*FString::Printf(TEXT("MCH_10_rail_%s"), Side)));
				Leg[FootControl] = Control(FName(*FString::Printf(TEXT("CTRL_Foot_%s"), Side)));
			}

			for (int32 WireIndex = 0; WireIndex < WireCount; ++WireIndex)
			{
				const TCHAR* Base = WireIndex < 2 ? TEXT("Wire010") : TEXT("Wire011");
				const TCHAR* Suffix = WireIndex % 2 == 0 ? TEXT("L") : TEXT("R");
				for (int32 BoneIndex = 0; BoneIndex < WireBoneCount[WireIndex]; ++BoneIndex)
				{
					K[WireSlotsStart + WireFirstBone[WireIndex] + BoneIndex] =
						Bone(FName(*FString::Printf(TEXT("%s_%02d_%s"), Base, BoneIndex, Suffix)));
				}
			}
			return K;
		}();
		return Keys;
	}

	// Blender MCH_Wire*_end heads (x,-y,z), carried by Body_008; same order as the wire slots.
	static const FVector WireTargets[WireCount] = {
		FVector(85.404587, -93.041565, 301.402069),
		FVector(-85.404587, -93.041565, 301.402069),
		FVector(84.952263, -87.202850, 316.234283),
		FVector(-84.952263, -87.202850, 316.234283),
	};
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

	// Element indices (and so existence) only change with the hierarchy topology.
	const int32 Topology = static_cast<int32>(Hierarchy->GetTopologyVersion());
	if (!bTopologyChecked || Topology != CheckedTopologyVersion || ElementIndices.Num() != ElementSlotCount)
	{
		LooseAnkle.bInitialized = LooseCylinder.bInitialized = false;
		bTopologyChecked = true;
		CheckedTopologyVersion = Topology;
		const TArray<FRigElementKey>& Keys = MechanismKeys();
		ElementIndices.SetNum(ElementSlotCount);
		for (int32 Slot = 0; Slot < ElementSlotCount; ++Slot)
		{
			ElementIndices[Slot] = Hierarchy->GetIndex(Keys[Slot]);
		}
		auto Found = [&](const int32 Slot)
		{
			return ElementIndices[Slot] != INDEX_NONE;
		};
		auto AllFound = [&Found](const int32 First, const int32 Count)
		{
			for (int32 Slot = First; Slot < First + Count; ++Slot)
			{
				if (!Found(Slot))
				{
					return false;
				}
			}
			return true;
		};

		bBodyAndHingesFound = AllFound(Body008, Head - Body008 + 1);
		LegIKFoundMask = 0;
		LegLinksFoundMask = 0;
		FootControlMask = 0;
		for (int32 SideIndex = 0; SideIndex < LegCount; ++SideIndex)
		{
			const int32 Leg = LegSlotsStart + SideIndex * LegSlotCount;
			bBodyAndHingesFound &= Found(Leg + Mid) && AllFound(Leg + FirstHinge, HingeCount);
			LegIKFoundMask |= Found(Leg + Upper) && Found(Leg + Mid) && Found(Leg + Lower00) && Found(Leg + Lower08)
				? 1 << SideIndex : 0;
			LegLinksFoundMask |= AllFound(Leg + Lower02, Rail - Lower02 + 1) ? 1 << SideIndex : 0;
			FootControlMask |= Found(Leg + FootControl) ? 1 << SideIndex : 0;
		}
		WireFoundMask = 0;
		for (int32 WireIndex = 0; WireIndex < WireCount; ++WireIndex)
		{
			WireFoundMask |= AllFound(WireSlotsStart + WireFirstBone[WireIndex], WireBoneCount[WireIndex])
				? 1 << WireIndex : 0;
		}
		bHeadControlFound = Found(HeadControl);
	}
	bValid = bBodyAndHingesFound;
	if (!bValid)
	{
		return;
	}

	const int32* const E = ElementIndices.GetData();
	auto LegElement = [E](const int32 SideIndex, const ELegSlot Slot)
	{
		return E[LegSlotsStart + SideIndex * LegSlotCount + Slot];
	};

	double BodyInputX[BodyInputCount];
	for (int32 Input = 0; Input < BodyInputCount; ++Input)
	{
		BodyInputX[Input] = ExtractTwistAngle(Hierarchy, E[BodyInputs[Input]], LocalX);
	}
	double MidTwist[LegCount];
	double HingeX[LegCount][HingeCount];
	for (int32 SideIndex = 0; SideIndex < LegCount; ++SideIndex)
	{
		MidTwist[SideIndex] = ExtractTwistAngle(Hierarchy, LegElement(SideIndex, Mid), LocalY);
		for (int32 Hinge = 0; Hinge < HingeCount; ++Hinge)
		{
			HingeX[SideIndex][Hinge] = ExtractTwistAngle(
				Hierarchy, LegElement(SideIndex, static_cast<ELegSlot>(FirstHinge + Hinge)), LocalX);
		}
	}
	auto InputAngle = [&HingeX](const int32 SideIndex, const ELegSlot Slot)
	{
		return HingeX[SideIndex][Slot - FirstHinge];
	};

	if (bSolveBody)
	{
		SetLocalAxisAngle(Hierarchy, E[Body006], LocalX, BodyInputX[Input006]);
		SetLocalAxisAngle(Hierarchy, E[Body002], LocalX, BodyInputX[Input002]);
		SetLocalAxisAngle(Hierarchy, E[Body001], LocalX, BodyInputX[Input001]);
		SetLocalAxisAngle(Hierarchy, E[Body007], LocalX, BodyInputX[Input007]);

		for (const EBodySlot Slot : {Body003, Body000, Body010, Body009, Body004})
		{
			SetLocalAxisAngle(Hierarchy, E[Slot], LocalX, 0.0);
		}

		const FVector Body000Tail(0.0, 69.400002, 217.886002);
		const FVector Body001Tail(0.0, 69.400002, 217.886002);
		const FVector Body009Tail(0.0, -82.5, 253.686005);
		const FVector Body007Tail(0.0, -82.5, 253.686005);
		const FVector PinF = BoneTail(Hierarchy, E[Body001], Body001Tail);
		const FVector PinD = BoneTail(Hierarchy, E[Body007], Body007Tail);
		MaxBodyLoopError = FMath::Max(
			SolveTwoHingeLoop(Hierarchy, E[Body003], E[Body000], Body000Tail, PinF, Iterations, Precision),
			SolveTwoHingeLoop(Hierarchy, E[Body010], E[Body009], Body009Tail, PinD, Iterations, Precision));

		// Blender: brk_Body_005 (parent Body_008, rotation locked) has only Copy Location(Body_006 tail).
		// Keep its rest rotation offset relative to Body_008, then move it to Body_006 tail (= Body_002 head).
		SetInitialLocal(Hierarchy, E[Break005]);
		FTransform BreakTransform = Hierarchy->GetGlobalTransformByIndex(E[Break005], false);
		BreakTransform.SetLocation(Hierarchy->GetGlobalTransformByIndex(E[Body002], false).GetLocation());
		Hierarchy->SetGlobalTransformByIndex(E[Break005], BreakTransform, false, true);

		FTransform HeadTransform = Hierarchy->GetGlobalTransformByIndex(E[Head], false);
		if (bHeadControlFound)
		{
			const double HeadPitch = ExtractTwistAngle(Hierarchy, E[HeadControl], LocalX);
			SetLocalAxisAngle(Hierarchy, E[HeadControl], LocalX, HeadPitch);
			HeadTransform.SetRotation(Hierarchy->GetGlobalTransformByIndex(E[HeadControl], false).GetRotation());
		}
		else
		{
			const FTransform InitialHeadLocal = Hierarchy->GetLocalTransformByIndex(E[Head], true);
			const FQuat LocalRotation = InitialHeadLocal.GetRotation() * FQuat(LocalX, BodyInputX[InputHead]);
			const FTransform Parent = Hierarchy->GetGlobalTransformByIndex(E[Break005], false);
			HeadTransform.SetRotation((Parent.GetRotation() * LocalRotation).GetNormalized());
		}
		Hierarchy->SetGlobalTransformByIndex(E[Head], HeadTransform, false, true);

		const FVector Head4Pin(0.0, -37.450001, 378.585999); // Blender MCH_head4_pin head, (x,-y,z)
		const FVector CurrentHead4Pin = CurrentRestPoint(Hierarchy, E[Head], Head4Pin);
		AimHingeFromRest(Hierarchy, E[Body004], CurrentHead4Pin, Head4Pin);
	}

	// Missing wire or leg bones stop the solve at the same point as an element-by-element check would:
	// wires up to the first incomplete one, legs up to the first incomplete stage of a side.
	if (bSolveWires)
	{
		for (int32 WireIndex = 0; WireIndex < WireCount; ++WireIndex)
		{
			bValid &= (WireFoundMask & (1 << WireIndex)) != 0;
			if (bValid)
			{
				const TConstArrayView<int32> Wire(E + WireSlotsStart + WireFirstBone[WireIndex], WireBoneCount[WireIndex]);
				MaxWireError = FMath::Max(
					MaxWireError,
					SolveWire(Hierarchy, Wire, WireTargets[WireIndex], E[Body008], Iterations, Precision));
			}
		}
	}

	if (bSolveLegs)
	{
		if ((BrokenLegMask & 2) == 0)
		{
			LooseAnkle.bInitialized = LooseCylinder.bInitialized = false;
		}
		const FTransform InputTargets[] = {FootTargetFL, FootTargetFR, FootTargetBL, FootTargetBR};
		const FVector Tgt06Rest[] = {
			FVector(219.461334, 327.262360, 127.621788),
			FVector(-219.461334, 327.262360, 127.621788),
			FVector(198.511246, -329.363708, 116.626938),
			FVector(-198.511246, -329.363708, 116.626938)};

		for (int32 SideIndex = 0; SideIndex < LegCount; ++SideIndex)
		{
			const int32 UpperBone = LegElement(SideIndex, Upper);
			const int32 MidBone = LegElement(SideIndex, Mid);
			const int32 Lower00Bone = LegElement(SideIndex, Lower00);
			const int32 Lower08Bone = LegElement(SideIndex, Lower08);
			bValid &= (LegIKFoundMask & (1 << SideIndex)) != 0;
			if (!bValid)
			{
				return;
			}

			SetLocalAxisAngle(Hierarchy, MidBone, LocalY, MidTwist[SideIndex]);
			SetLocalAxisAngle(Hierarchy, Lower00Bone, LocalX, 0.0);

			const int32 FootControlElement = LegElement(SideIndex, FootControl);
			const bool bHasFootControl = (FootControlMask & (1 << SideIndex)) != 0;
			FTransform TargetTransform = bHasFootControl
				? Hierarchy->GetGlobalTransformByIndex(FootControlElement, false)
				: Hierarchy->GetGlobalTransformByIndex(Lower08Bone, true);
			if (bTargetsAreFootTips && bHasFootControl)
			{
				// CTRL_Foot_* rests at the ankle; it carries the toe tip at its rest offset.
				TargetTransform.SetLocation(CurrentRestPoint(Hierarchy, FootControlElement, GetToeTipRest(SideIndex)));
			}
			if (bUseLocomotorTargets)
			{
				TargetTransform = InputTargets[SideIndex];
				if (bHasFootControl)
				{
					Hierarchy->SetGlobalTransformByIndex(FootControlElement, TargetTransform, false, true);
				}
			}
			if ((BrokenLegMask & (1 << SideIndex)) != 0)
			{
				const double AnkleInput = ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX);
				const int32 Cylinder = LegElement(SideIndex, Lower15);
				const double CylinderInput = ExtractTwistAngle(Hierarchy, Cylinder, LocalX);
				// The removed toe chain no longer determines the contact point.
				SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, 0.0);
				MaxLegError = FMath::Max(MaxLegError, SolveLegToPoint(Hierarchy, UpperBone, Lower00Bone,
					Lower08Bone, GetStumpContactRest(SideIndex), TargetTransform.GetLocation(), Iterations, Precision));
				if (BrokenSupportAlpha > UE_DOUBLE_SMALL_NUMBER)
				{
					const FVector Up = ExecuteContext.GetToWorldSpaceTransform().InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
					StandStumpUpright(Hierarchy, UpperBone, Lower00Bone, Lower08Bone,
						GetStumpContactRest(SideIndex), Up, BrokenSupportAlpha);
				}
				if (SideIndex == 1)
				{
					// The reviewed FR links stay attached, but no longer close the powered foot mechanism.
					for (const auto Slot : {Lower05, Lower15, Lower11, Lower09, Lower06})
						SetInitialLocal(Hierarchy, LegElement(SideIndex, Slot));
					SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, 0.0);
					const FTransform& ToWorld = ExecuteContext.GetToWorldSpaceTransform();
					const double DeltaTime = FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, 0.1);
					// A lifted foot target is not the floor: loose parts can hang below it during a step.
					const double FloorZ = ToWorld.TransformPosition(GetToeTipRest(SideIndex)).Z;
					const FVector AnkleEnd = Hierarchy->GetGlobalTransformByIndex(LegElement(SideIndex, Lower05), true).GetLocation();
					const FVector AnkleCenter = FMath::Lerp(Hierarchy->GetGlobalTransformByIndex(Lower08Bone, true).GetLocation(),
						AnkleEnd, 0.7);
					UpdateLooseHinge(Hierarchy, Lower08Bone, AnkleCenter, AnkleEnd, FloorZ + 2.0, ToWorld, DeltaTime, AnkleInput, LooseAnkle);
					SetLocalAxisAngle(Hierarchy, LegElement(SideIndex, Lower06), LocalX, LooseAnkle.Angle);
					const FVector CylinderEnd = Hierarchy->GetGlobalTransformByIndex(LegElement(SideIndex, Lower11), true).GetLocation();
					const FVector CylinderCenter = FMath::Lerp(Hierarchy->GetGlobalTransformByIndex(Cylinder, true).GetLocation(), CylinderEnd, 0.5);
					UpdateLooseHinge(Hierarchy, Cylinder, CylinderCenter, CylinderEnd, FloorZ + 5.0, ToWorld, DeltaTime, CylinderInput, LooseCylinder);
				}

				continue;
			}

			const bool bLeftLimit = SideIndex == 0 || SideIndex == 2;
			// Blender Limit Rotation (LOCAL X): FL/BL [-9, +20] deg, FR/BR [-20, +9] deg.
			// The FBX -> UE conversion mirrors Y, which flips the sign of local-X angles.
			const double Lower08Min = FMath::DegreesToRadians(bLeftLimit ? -20.0 : -9.0);
			const double Lower08Max = FMath::DegreesToRadians(bLeftLimit ? 9.0 : 20.0);

			const int32 Lower05Bone = LegElement(SideIndex, Lower05);
			const int32 Lower04Bone = LegElement(SideIndex, Lower04);
			const int32 Lower03Bone = LegElement(SideIndex, Lower03);
			const int32 Lower01Bone = LegElement(SideIndex, Lower01);
			double Angle08 = InputAngle(SideIndex, Lower08);
			double Angle05 = InputAngle(SideIndex, Lower05);
			double Angle04 = InputAngle(SideIndex, Lower04);
			double Angle03 = InputAngle(SideIndex, Lower03);
			const double Angle01 = InputAngle(SideIndex, Lower01);
			auto ApplyFootAngles = [&]()
			{
				SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, FMath::Clamp(Angle08, Lower08Min, Lower08Max));
				SetLocalAxisAngle(Hierarchy, Lower05Bone, LocalX, Angle05);
				SetLocalAxisAngle(Hierarchy, Lower04Bone, LocalX, Angle04);
				SetLocalAxisAngle(Hierarchy, Lower03Bone, LocalX, Angle03);
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, Angle01);
			};

			if (!bTargetsAreFootTips)
			{
				ApplyFootAngles();
				MaxLegError = FMath::Max(
					MaxLegError,
					SolveLeg(Hierarchy, UpperBone, Lower00Bone, Lower08Bone, TargetTransform.GetLocation(), Iterations, Precision));
			}
			else
			{
				const double Fold = FootFolds.IsValidIndex(SideIndex) ? FMath::Clamp(FootFolds[SideIndex], -1.0, 1.0) : 0.0;
				const double RestWeight = 1.0 - FMath::SmoothStep(0.0, 1.0, FMath::Clamp(WakeProgress, 0.0, 1.0));
				const double Upright = (1.0 - RestWeight) * (ShinUprightWeights.IsValidIndex(SideIndex)
					? FMath::Clamp(ShinUprightWeights[SideIndex], 0.0, 1.0)
					: 1.0);
				const double Compression = AnkleCompressions.IsValidIndex(SideIndex)
					? FMath::Clamp(AnkleCompressions[SideIndex], 0.0, 1.0)
					: 0.0;

				// (a) Foot shape. Lower04 folds by the full angle, Lower05/brk_Lower03 by half each,
				// so their alternating bends roughly cancel and the fold changes shape, not shin direction.
				const double FoldRadians = FMath::DegreesToRadians(FootFoldAngle) * Fold;
				Angle05 += RestBendSign(Hierarchy, Lower08Bone, Lower05Bone, Lower04Bone) * 0.5 * FoldRadians;
				Angle04 += RestBendSign(Hierarchy, Lower05Bone, Lower04Bone, Lower03Bone) * FoldRadians;
				Angle03 += RestBendSign(Hierarchy, Lower04Bone, Lower03Bone, Lower01Bone) * 0.5 * FoldRadians;
				const double Base08 = Angle08
					+ RestBendSign(Hierarchy, Lower00Bone, Lower08Bone, Lower05Bone)
					* FMath::DegreesToRadians(AnkleCompressionAngle) * Compression;
				const double Base03 = Angle03;

				const FVector ToeTarget = TargetTransform.GetLocation();
				const FVector ToeRest = GetToeTipRest(SideIndex);
				const FVector ShinRest =
					Hierarchy->GetGlobalTransformByIndex(Lower01Bone, true).GetLocation()
					- Hierarchy->GetGlobalTransformByIndex(Lower03Bone, true).GetLocation();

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
					SolveLegToPoint(Hierarchy, UpperBone, Lower00Bone, Lower01Bone, ToeRest, ToeTarget, Iterations, Precision);

					if (Upright <= 0.0 || Pass + 1 == FootTipPasses)
					{
						continue;
					}
					const FTransform Shin = Hierarchy->GetGlobalTransformByIndex(Lower03Bone, false);
					const FVector ShinAxis = Shin.GetRotation().RotateVector(LocalX).GetSafeNormal();
					// Only the correction actually applied contributes, so a capped brk_Lower03 does not wind up.
					const double AppliedActual = (Angle08 - Base08) + (Angle03 - Base03);
					ShinCorrection = AppliedActual + SignedAngleAroundAxis(
						Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false).GetLocation() - Shin.GetLocation(),
						ShinRest,
						ShinAxis);
				}
				MaxLegError = FMath::Max(
					MaxLegError,
					FVector::Distance(CurrentRestPoint(Hierarchy, Lower01Bone, ToeRest), ToeTarget));
			}

			const int32 Lower12Bone = LegElement(SideIndex, Lower12);
			SetLocalAxisAngle(Hierarchy, Lower12Bone, LocalX, InputAngle(SideIndex, Lower12));

			const int32 Lower02Bone = LegElement(SideIndex, Lower02);
			const int32 Lower13Bone = LegElement(SideIndex, Lower13);
			const int32 Lower06Bone = LegElement(SideIndex, Lower06);
			const int32 Lower15Bone = LegElement(SideIndex, Lower15);
			const int32 Lower11Bone = LegElement(SideIndex, Lower11);
			const int32 Lower09Bone = LegElement(SideIndex, Lower09);
			const int32 Lower10Bone = LegElement(SideIndex, Lower10);
			const int32 Lower14Bone = LegElement(SideIndex, Lower14);
			const int32 RailBone = LegElement(SideIndex, Rail);
			bValid &= (LegLinksFoundMask & (1 << SideIndex)) != 0;
			if (!bValid)
			{
				return;
			}

			SetInitialLocal(Hierarchy, Lower02Bone);
			SetInitialLocal(Hierarchy, Lower13Bone);
			SetInitialLocal(Hierarchy, Lower06Bone);
			SetInitialLocal(Hierarchy, Lower15Bone);
			SetInitialLocal(Hierarchy, Lower11Bone);
			SetInitialLocal(Hierarchy, Lower09Bone);
			SetInitialLocal(Hierarchy, RailBone);
			SetInitialLocal(Hierarchy, Lower10Bone);
			SetInitialLocal(Hierarchy, Lower14Bone);

			const FVector Pin02 = Hierarchy->GetGlobalTransformByIndex(Lower02Bone, false).GetLocation();
			const FVector Pin13 = Hierarchy->GetGlobalTransformByIndex(Lower13Bone, false).GetLocation();
			AimHingeFromRest(
				Hierarchy,
				Lower02Bone,
				Pin13,
				Hierarchy->GetGlobalTransformByIndex(Lower13Bone, true).GetLocation());
			AimHingeFromRest(
				Hierarchy,
				Lower13Bone,
				Pin02,
				Hierarchy->GetGlobalTransformByIndex(Lower02Bone, true).GetLocation());

			const FVector Tgt06 = CurrentRestPoint(Hierarchy, Lower04Bone, Tgt06Rest[SideIndex]);
			AimHingeFromRest(Hierarchy, Lower06Bone, Tgt06, Tgt06Rest[SideIndex]);

			const FVector Pin11 = Hierarchy->GetGlobalTransformByIndex(Lower12Bone, false).GetLocation();
			AimHingeFromRest(
				Hierarchy,
				Lower15Bone,
				Pin11,
				Hierarchy->GetGlobalTransformByIndex(Lower12Bone, true).GetLocation());

			FTransform Lower11Transform = Hierarchy->GetGlobalTransformByIndex(Lower11Bone, false);
			const FTransform Lower15Transform = Hierarchy->GetGlobalTransformByIndex(Lower15Bone, false);
			const FQuat Lower11FollowOffset =
				Hierarchy->GetGlobalTransformByIndex(Lower15Bone, true).GetRotation().Inverse()
				* Hierarchy->GetGlobalTransformByIndex(Lower11Bone, true).GetRotation();
			Lower11Transform.SetLocation(Pin11);
			Lower11Transform.SetRotation(
				(Lower15Transform.GetRotation() * Lower11FollowOffset).GetNormalized());
			Hierarchy->SetGlobalTransformByIndex(Lower11Bone, Lower11Transform, false, true);

			const FVector Pin09 = Hierarchy->GetGlobalTransformByIndex(Lower09Bone, false).GetLocation();
			const FTransform RailInitial = Hierarchy->GetGlobalTransformByIndex(RailBone, true);
			const FTransform RailCurrent = Hierarchy->GetGlobalTransformByIndex(RailBone, false);
			const FVector RailInitialEnd = Hierarchy->GetGlobalTransformByIndex(Lower10Bone, true).GetLocation();
			const FVector RailCurrentEnd = RailCurrent.TransformPosition(RailInitial.InverseTransformPosition(RailInitialEnd));
			const FVector RailAxis = (RailCurrentEnd - RailCurrent.GetLocation()).GetSafeNormal();
			const double RailLength = FVector::Distance(RailCurrent.GetLocation(), RailCurrentEnd);
			const FVector SliderPosition = SolveSlider(
				RailCurrent.GetLocation(), RailAxis, RailLength, Pin09, 34.6);

			FTransform Lower10Local = Hierarchy->GetLocalTransformByIndex(Lower10Bone, true);
			Lower10Local.SetLocation(RailCurrent.InverseTransformPosition(SliderPosition));
			Hierarchy->SetLocalTransformByIndex(Lower10Bone, Lower10Local, false, true);
			SetInitialLocal(Hierarchy, Lower14Bone);
			AimHingeFromRest(Hierarchy, Lower09Bone, SliderPosition, RailInitialEnd);

			SetLocalAxisAngle(Hierarchy, LegElement(SideIndex, Lower07), LocalX, InputAngle(SideIndex, Lower07));
		}
	}
}
