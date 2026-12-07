// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/RigUnits/TerRigUnit_MuleMechanism.h"
#include "Animation/RigUnits/TerRigUnit_MuleGait.h"
#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Animation/RigUnits/TerRigUnit_MuleComboStomp.h"
#include "Animation/RigUnits/TerMuleSweep.h"
#include "Animation/RigUnits/TerMuleHeavyPlant.h"

#include "Rigs/RigHierarchy.h"
#include "Components/SkeletalMeshComponent.h"

namespace Ter::MuleRig
{
	static const FVector LocalX = FVector::XAxisVector;
	static const FVector LocalZ = FVector::ZAxisVector;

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

	static int32 FrontShoulderIndex(const URigHierarchy* Hierarchy, const int32 Upper)
	{
		static const FName FrontBones[] = {TEXT("Leg_FL_Upper"), TEXT("Leg_FR_Upper")};
		const FName Name = Hierarchy->GetKey(Upper).Name;
		static const FName SteeringBones[] = {TEXT("Leg_FL_Steering"), TEXT("Leg_FR_Steering")};
		const int32 Front = Name == FrontBones[0] ? 0 : (Name == FrontBones[1] ? 1 : INDEX_NONE);
		return Front != INDEX_NONE && Hierarchy->GetIndex(Bone(SteeringBones[Front])) != INDEX_NONE ? Front : INDEX_NONE;
	}

	// The imported Upper head is not the shoulder wheel's center, and the wheel axle is
	// tilted relative to rig X. Keep both the rigid part and the IK Jacobian on the mesh axle.
	static FVector PelvisPitchAxis(const URigHierarchy* Hierarchy, const int32 Upper)
	{
		const int32 Front = FrontShoulderIndex(Hierarchy, Upper);
		const FVector Axis = Front != INDEX_NONE ? GetFrontShoulderAxisRest(Front) : LocalX;
		return Hierarchy->GetGlobalTransformByIndex(Upper, true).GetRotation().UnrotateVector(Axis).GetSafeNormal();
	}

	static int32 FrontSteeringBone(const URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid)
	{
		return FrontShoulderIndex(Hierarchy, Upper) != INDEX_NONE ? Hierarchy->GetFirstParent(Mid) : INDEX_NONE;
	}

	static FVector PelvisPivotLocal(const URigHierarchy* Hierarchy, const int32 Upper)
	{
		const int32 Front = FrontShoulderIndex(Hierarchy, Upper);
		return Front != INDEX_NONE ? Hierarchy->GetGlobalTransformByIndex(Upper, true).InverseTransformPosition(
			GetFrontShoulderPivotRest(Front)) : FVector::ZeroVector;
	}

	static void SetPivotedHingeAngle(URigHierarchy* Hierarchy, const int32 Element, const FVector& Axis,
		const FVector& Pivot, const double Angle)
	{
		FTransform Local = Hierarchy->GetLocalTransformByIndex(Element, true);
		const FVector PivotInParent = Local.TransformPosition(Pivot);
		Local.SetRotation((Local.GetRotation() * FQuat(Axis, Angle)).GetNormalized());
		Local.SetTranslation(PivotInParent - Local.TransformVector(Pivot));
		Hierarchy->SetTransform(Hierarchy->Get<FRigTransformElement>(Element), Local, ERigTransformType::CurrentLocal, true, false, true);
	}

	static void SetPelvisPitchAngle(URigHierarchy* Hierarchy, const int32 Upper, const double Angle)
	{
		SetPivotedHingeAngle(Hierarchy, Upper, PelvisPitchAxis(Hierarchy, Upper), PelvisPivotLocal(Hierarchy, Upper), Angle);
	}

	struct FFootContactLimits
	{
		int32 Ankle, Shin;
		double AnkleMin, AnkleMax, ShinMin, ShinMax;
	};

	struct FLegMotionLimits
	{
		FVector4d Angles;
		double Step;
		double RollTravel = 45.0 * UE_DOUBLE_PI / 180.0;
		double HingeAllowance = 0.0;
		double SideStep = UE_DOUBLE_PI;
		double DampingSquared = 4.0;

		double JointStep(int32 Index) const
		{
			return Index == 1 || Index == 2 ? FMath::Min(Step, SideStep) : Step;
		}
	};

	// Reference-relative travel: shoulder axle, rear steering yaw, housing roll, knee bend.
	// Front steering link and housing each have a separate single-axis bearing.
	// A valid axle alone does not prevent the redundant chain from folding upside down.
	static constexpr double LegTravel[] = {85.0 * UE_DOUBLE_PI / 180.0, 85.0 * UE_DOUBLE_PI / 180.0,
		45.0 * UE_DOUBLE_PI / 180.0, 135.0 * UE_DOUBLE_PI / 180.0};
	static constexpr double PlantHingeAllowance = 30.0 * UE_DOUBLE_PI / 180.0;
	struct FLegTravel
	{
		FVector4d Min, Max;

		FLegTravel(bool bFrontLeg, double Roll, double Extra = 0.0)
		{
			Max = FVector4d(LegTravel[0] + Extra, LegTravel[1], Roll, LegTravel[3] + Extra);
			Min = -Max;
			// The fore and hind legs point in opposite directions around their pitch axles.
			constexpr double HipDown = 105.0 * UE_DOUBLE_PI / 180.0;
			if (bFrontLeg) Min.X = FMath::Min(Min.X, -HipDown);
			else Max.X = FMath::Max(Max.X, HipDown);
		}
	};
	static const FLegTravel FrontTravelEnvelope(true, FMath::DegreesToRadians(135.0), PlantHingeAllowance);
	static const FLegTravel FrontTravel(true, LegTravel[2]);
	static const FLegTravel RearTravel(false, LegTravel[2]);

	static FVector4d LegAngles(const URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee)
	{
		const int32 Front = FrontShoulderIndex(Hierarchy, Upper);
		if (Front != INDEX_NONE)
		{
			const FVector Roll = Hierarchy->GetGlobalTransformByIndex(Mid, true).GetRotation().UnrotateVector(GetFrontHousingAxisRest(Front));
			const int32 Steering = FrontSteeringBone(Hierarchy, Upper, Mid);
			const FVector Yaw = Hierarchy->GetGlobalTransformByIndex(Steering, true).GetRotation().UnrotateVector(GetFrontSteeringAxisRest(Front));
			return FVector4d(ExtractTwistAngle(Hierarchy, Upper, PelvisPitchAxis(Hierarchy, Upper)), ExtractTwistAngle(Hierarchy, Steering, Yaw),
				ExtractTwistAngle(Hierarchy, Mid, Roll), ExtractTwistAngle(Hierarchy, Knee, LocalX));
		}
		const FTransform RestKnee = Hierarchy->GetGlobalTransformByIndex(Knee, true);
		const FVector Neck = (RestKnee.GetLocation() - Hierarchy->GetGlobalTransformByIndex(Mid, true).GetLocation()).GetSafeNormal();
		const FVector RollLocal = RestKnee.GetRotation().UnrotateVector(Neck);
		const FQuat Delta = Hierarchy->GetLocalTransformByIndex(Knee, true).GetRotation().Inverse()
			* Hierarchy->GetLocalTransformByIndex(Knee, false).GetRotation();
		const double Roll = SignedAngleAroundAxis(LocalX, Delta.RotateVector(LocalX), RollLocal);
		const FQuat Bend = FQuat(RollLocal, -Roll) * Delta;
		return FVector4d(ExtractTwistAngle(Hierarchy, Upper, PelvisPitchAxis(Hierarchy, Upper)),
			ExtractTwistAngle(Hierarchy, Mid, LocalZ), Roll, FMath::UnwindRadians(2.0 * FMath::Atan2(Bend.X, Bend.W)));
	}

	static void ApplyLegAngles(URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee,
		const FVector4d& Angles)
	{
		SetPelvisPitchAngle(Hierarchy, Upper, Angles[0]);
		const int32 Front = FrontShoulderIndex(Hierarchy, Upper);
		if (Front != INDEX_NONE)
		{
			const int32 Steering = FrontSteeringBone(Hierarchy, Upper, Mid);
			const FTransform RestSteering = Hierarchy->GetGlobalTransformByIndex(Steering, true);
			SetPivotedHingeAngle(Hierarchy, Steering, RestSteering.GetRotation().UnrotateVector(GetFrontSteeringAxisRest(Front)),
				RestSteering.InverseTransformPosition(GetFrontSteeringPivotRest(Front)), Angles[1]);
			const FTransform RestMid = Hierarchy->GetGlobalTransformByIndex(Mid, true);
			SetPivotedHingeAngle(Hierarchy, Mid, RestMid.GetRotation().UnrotateVector(GetFrontHousingAxisRest(Front)),
				RestMid.InverseTransformPosition(GetFrontHousingPivotRest(Front)), Angles[2]);
			FTransform Local = Hierarchy->GetLocalTransformByIndex(Knee, true);
			Local.SetRotation((Local.GetRotation() * FQuat(LocalX, Angles[3])).GetNormalized());
			Hierarchy->SetTransform(Hierarchy->Get<FRigTransformElement>(Knee), Local, ERigTransformType::CurrentLocal, true, false, true);
			return;
		}
		SetLocalAxisAngle(Hierarchy, Mid, LocalZ, Angles[1]);
		const FTransform Rest = Hierarchy->GetGlobalTransformByIndex(Knee, true);
		const FVector Roll = Rest.GetRotation().UnrotateVector((Rest.GetLocation()
			- Hierarchy->GetGlobalTransformByIndex(Mid, true).GetLocation()).GetSafeNormal());
		FTransform Local = Hierarchy->GetLocalTransformByIndex(Knee, true);
		Local.SetRotation((Local.GetRotation() * FQuat(Roll, Angles[2]) * FQuat(LocalX, Angles[3])).GetNormalized());
		Hierarchy->SetLocalTransformByIndex(Knee, Local, false, true);
	}

	static void PresentLegRoll(URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee)
	{
		// Front linkage yaw and housing roll already live on their own physical bearings.
		if (FrontShoulderIndex(Hierarchy, Upper) != INDEX_NONE) return;
		const FVector4d Angles = LegAngles(Hierarchy, Upper, Mid, Knee);
		const FTransform RestMid = Hierarchy->GetGlobalTransformByIndex(Mid, true);
		const FVector Roll = RestMid.GetRotation().UnrotateVector((Hierarchy->GetGlobalTransformByIndex(Knee, true).GetLocation()
			- RestMid.GetLocation()).GetSafeNormal());
		FTransform Local = Hierarchy->GetLocalTransformByIndex(Mid, true);
		Local.SetRotation((Local.GetRotation() * FQuat(LocalZ, Angles[1]) * FQuat(Roll, Angles[2])).GetNormalized());
		// Near-equal quaternion writes can be skipped by the hierarchy. Force both halves of
		// the roll transfer so even a tiny neck roll cannot remain on the cylinder hinge.
		Hierarchy->SetTransform(Hierarchy->Get<FRigTransformElement>(Mid), Local, ERigTransformType::CurrentLocal, true, false, true);
		Local = Hierarchy->GetLocalTransformByIndex(Knee, true);
		Local.SetRotation((Local.GetRotation().GetNormalized() * FQuat(LocalX, Angles[3])).GetNormalized());
		Hierarchy->SetTransform(Hierarchy->Get<FRigTransformElement>(Knee), Local, ERigTransformType::CurrentLocal, true, false, true);
	}

	static void ConstrainLegPose(URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee,
		const FLegTravel& Travel, const bool bResetInvalid = false)
	{
		FVector4d Angles = LegAngles(Hierarchy, Upper, Mid, Knee);
		bool bOutside = false;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const double Bounded = FMath::Clamp(Angles[Index], Travel.Min[Index], Travel.Max[Index]);
			bOutside |= !FMath::IsNearlyEqual(Angles[Index], Bounded, UE_DOUBLE_SMALL_NUMBER);
			Angles[Index] = Bounded;
		}
		if (!bOutside && FrontShoulderIndex(Hierarchy, Upper) == INDEX_NONE) return;
		// An old invalid cached fold is not a valid starting point for the bounded solver.
		if (bResetInvalid && bOutside) Angles = FVector4d(0.0, 0.0, 0.0, 0.0);
		ApplyLegAngles(Hierarchy, Upper, Mid, Knee, Angles);
	}

	// Front linkage/housing rotate directly about their measured bearings. Rear legs retain
	// their virtual neck roll, transferred to the housing by PresentLegRoll after solving.
	// A damped 3x3 solve keeps this bounded and allocation-free. Foot contact can additionally use
	// the existing ankle/shin hinge ranges when a tucked foot makes the target unreachable.
	static double SolveLegToPoint(
		URigHierarchy* Hierarchy, const int32 Upper, const int32 Mid, const int32 Knee,
		const int32 EffectorBone, const FVector& EffectorRest, const FVector& Target,
		const int32 Iterations, const double Precision,
		const FVector& Up = FVector::UpVector, const double SupportAlpha = 0.0,
		const FFootContactLimits* Foot = nullptr, const FLegMotionLimits* Motion = nullptr, const bool bTryReference = true,
		const int32 PostureBone = INDEX_NONE, const bool bLockSideAxes = false, const FVector4d& RestAngles = FVector4d(0, 0, 0, 0))
	{
		const FVector PitchLocal = PelvisPitchAxis(Hierarchy, Upper);
		const int32 Front = FrontShoulderIndex(Hierarchy, Upper);
		const int32 SteeringBone = FrontSteeringBone(Hierarchy, Upper, Mid);
		const double RollTravel = Motion ? Motion->RollTravel : (Front != INDEX_NONE && PostureBone != INDEX_NONE ? FMath::DegreesToRadians(135.0) : LegTravel[2]);
		const double Extra = Motion ? Motion->HingeAllowance : 0.0;
		const FTransform RestSteering = Front != INDEX_NONE ? Hierarchy->GetGlobalTransformByIndex(SteeringBone, true) : FTransform::Identity;
		const FVector YawInSteering = Front != INDEX_NONE ? RestSteering.GetRotation().UnrotateVector(GetFrontSteeringAxisRest(Front)) : LocalZ;
		const FVector SteeringPivot = Front != INDEX_NONE ? RestSteering.InverseTransformPosition(GetFrontSteeringPivotRest(Front)) : FVector::ZeroVector;
		const FTransform RestMid = Hierarchy->GetGlobalTransformByIndex(Mid, true);
		const FLegTravel Travel(RestMid.GetLocation().Y > Hierarchy->GetGlobalTransformByIndex(Upper, true).GetLocation().Y, RollTravel, Extra);
		const FVector Neck = (Hierarchy->GetGlobalTransformByIndex(Knee, true).GetLocation() - RestMid.GetLocation()).GetSafeNormal();
		const FVector RollInMid = RestMid.GetRotation().UnrotateVector(Front != INDEX_NONE ? GetFrontHousingAxisRest(Front) : Neck);
		const FVector HousingPivot = Front != INDEX_NONE ? RestMid.InverseTransformPosition(GetFrontHousingPivotRest(Front)) : FVector::ZeroVector;
		const int32 Joints[] = {Upper, Front != INDEX_NONE ? SteeringBone : Mid, Front != INDEX_NONE ? Mid : Knee, Knee, Foot ? Foot->Ankle : INDEX_NONE, Foot ? Foot->Shin : INDEX_NONE};
		int32 Bones[6] = {Upper, Mid, Knee};
		int32 BoneCount = 3;
		if (Front != INDEX_NONE) { Bones[1] = SteeringBone; Bones[2] = Mid; Bones[3] = Knee; BoneCount = 4; }
		if (Foot) { Bones[BoneCount++] = Foot->Ankle; Bones[BoneCount++] = Foot->Shin; }
		const int32 JointCount = Foot ? 6 : 4;
		const double Damping = Motion ? Motion->DampingSquared : 4.0;
		FVector4d Angles = LegAngles(Hierarchy, Upper, Mid, Knee);
		const FVector ShinLocal = Hierarchy->GetGlobalTransformByIndex(Knee, false).InverseTransformPosition(
			Hierarchy->GetGlobalTransformByIndex(PostureBone == INDEX_NONE ? EffectorBone : PostureBone, false).GetLocation());
		const double DesiredShinUp = -FMath::Sin(FMath::DegreesToRadians(75.0)) * ShinLocal.Size();
		double BestError = TNumericLimits<double>::Max();
		double BestPostureError = TNumericLimits<double>::Max();
		FTransform BestPose[6];
		for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
		{
			const FVector Effector = CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest);
			const FVector Error = Target - Effector;
			const double DistSquared = Error.SizeSquared();
			const double PostureError = PostureBone != INDEX_NONE ? FMath::Abs(DesiredShinUp - FVector::DotProduct(
				Hierarchy->GetGlobalTransformByIndex(Knee, false).TransformVectorNoScale(ShinLocal), Up)) : 0.0;
			const bool bBothInContact = PostureBone != INDEX_NONE && DistSquared <= FMath::Square(Precision) && BestError <= FMath::Square(Precision);
			if (bBothInContact ? PostureError < BestPostureError : DistSquared < BestError)
			{
				BestError = DistSquared;
				BestPostureError = PostureError;
				for (int32 Index = 0; Index < BoneCount; ++Index) BestPose[Index] = Hierarchy->GetLocalTransformByIndex(Bones[Index], false);
			}

			const FTransform Hip = Hierarchy->GetGlobalTransformByIndex(Upper, false);
			const FTransform Steering = Hierarchy->GetGlobalTransformByIndex(Mid, false);
			const FTransform SteeringLink = Front != INDEX_NONE ? Hierarchy->GetGlobalTransformByIndex(SteeringBone, false) : Steering;
			const FTransform Lower = Hierarchy->GetGlobalTransformByIndex(Knee, false);
			FVector Axes[] = {Hip.GetRotation().RotateVector(PitchLocal), SteeringLink.GetRotation().RotateVector(YawInSteering),
				Steering.GetRotation().RotateVector(RollInMid), Lower.GetRotation().RotateVector(LocalX), FVector::ZeroVector, FVector::ZeroVector};
			FVector Origins[] = {Hip.TransformPosition(PelvisPivotLocal(Hierarchy, Upper)), SteeringLink.TransformPosition(SteeringPivot),
				Front != INDEX_NONE ? Steering.TransformPosition(HousingPivot) : Lower.GetLocation(), Lower.GetLocation(), FVector::ZeroVector, FVector::ZeroVector};
			for (int32 Index = 4; Index < JointCount; ++Index)
			{
				const FTransform Joint = Hierarchy->GetGlobalTransformByIndex(Joints[Index], false);
				Axes[Index] = Joint.GetRotation().RotateVector(LocalX);
				Origins[Index] = Joint.GetLocation();
			}
			FVector J[6];
			for (int32 Index = 0; Index < JointCount; ++Index)
			{
				J[Index] = FVector::CrossProduct(Axes[Index], Effector - Origins[Index]);
			}
			double Delta[6] = {};
			bool Fixed[6] = {};
			double MinStep[6], MaxStep[6];
			for (int32 Index = 0; Index < JointCount; ++Index)
			{
				MinStep[Index] = -UE_DOUBLE_PI;
				MaxStep[Index] = UE_DOUBLE_PI;
				if (Index < 4)
				{
					MinStep[Index] = Travel.Min[Index] - Angles[Index];
					MaxStep[Index] = Travel.Max[Index] - Angles[Index];
					if (Motion)
					{
						const double FrameDelta = FMath::UnwindRadians(Angles[Index] - Motion->Angles[Index]);
						const double Step = Motion->JointStep(Index);
						MinStep[Index] = FMath::Max(MinStep[Index], -Step - FrameDelta);
						MaxStep[Index] = FMath::Min(MaxStep[Index], Step - FrameDelta);
					}
					if (bLockSideAxes && (Index == 1 || Index == 2)) MinStep[Index] = MaxStep[Index] = 0.0;
				}
				else if (Index >= 4)
				{
					const double Angle = ExtractTwistAngle(Hierarchy, Joints[Index], LocalX);
					MinStep[Index] = (Index == 4 ? Foot->AnkleMin : Foot->ShinMin) - Angle;
					MaxStep[Index] = (Index == 4 ? Foot->AnkleMax : Foot->ShinMax) - Angle;
				}
			}
			// Remove motion spent at a joint bound and solve the remaining joints again.
			// The core bounds are shared by every solve/pass in this frame, not reset per iteration.
			for (int32 BoundPass = 0; BoundPass < 2 * JointCount + 1; ++BoundPass)
			{
				FVector Rows[] = {FVector(Damping, 0, 0), FVector(0, Damping, 0), FVector(0, 0, Damping)};
				FVector Residual = Error;
				for (int32 Index = 0; Index < JointCount; ++Index)
				{
					if (Fixed[Index]) Residual -= J[Index] * Delta[Index];
					else for (int32 Row = 0; Row < 3; ++Row) Rows[Row] += J[Index] * J[Index][Row];
				}
				const FVector Cofactors[] = {FVector::CrossProduct(Rows[1], Rows[2]),
					FVector::CrossProduct(Rows[2], Rows[0]), FVector::CrossProduct(Rows[0], Rows[1])};
				const double Determinant = FVector::DotProduct(Rows[0], Cofactors[0]);
				const FVector Solution = (Cofactors[0] * Residual.X + Cofactors[1] * Residual.Y + Cofactors[2] * Residual.Z) / Determinant;
				for (int32 Index = 0; Index < JointCount; ++Index)
					if (!Fixed[Index]) Delta[Index] = FVector::DotProduct(J[Index], Solution);
				bool bHitBound = false;
				for (int32 Index = 0; Index < JointCount; ++Index)
				{
					if (Fixed[Index]) continue;
					const double Bounded = FMath::Clamp(Delta[Index], MinStep[Index], MaxStep[Index]);
					if (!FMath::IsNearlyEqual(Bounded, Delta[Index], UE_DOUBLE_SMALL_NUMBER))
					{
						Delta[Index] = Bounded;
						Fixed[Index] = bHitBound = true;
					}
				}
				if (!bHitBound)
				{
					// A bound chosen before the other joints settled may now need to move inward.
					// Release it using the damped least-squares gradient instead of freezing a bad fold.
					FVector Remaining = -Error;
					for (int32 Index = 0; Index < JointCount; ++Index) Remaining += J[Index] * Delta[Index];
					int32 Release = INDEX_NONE;
					double WorstGradient = UE_DOUBLE_KINDA_SMALL_NUMBER;
					for (int32 Index = 0; Index < JointCount; ++Index)
					{
						if (!Fixed[Index]) continue;
						const double Gradient = FVector::DotProduct(J[Index], Remaining) + Damping * Delta[Index];
						const double Violation = FMath::IsNearlyEqual(Delta[Index], MinStep[Index], UE_DOUBLE_SMALL_NUMBER)
							? -Gradient : Gradient;
						if (Violation > WorstGradient) { WorstGradient = Violation; Release = Index; }
					}
					if (Release == INDEX_NONE) break;
					Fixed[Release] = false;
				}
			}

			// The redundant degree of freedom returns toward rest instead of accumulating twist.
			// Use the exact contact null space even while approaching a distant goal; otherwise a
			// folded seed can remain trapped against a travel limit. Stump support takes over near contact.
			if (PostureBone != INDEX_NONE && Foot)
			{
				// Use the ankle/shin freedom to lay the bar across while keeping the toe planted.
				const FVector Direction = Lower.TransformVectorNoScale(ShinLocal).GetSafeNormal();
				double Gradient[6] = {};
				FVector Rows[] = {FVector(4, 0, 0), FVector(0, 4, 0), FVector(0, 0, 4)};
				FVector ContactGradient = FVector::ZeroVector;
				for (int32 Index = 0; Index < JointCount; ++Index)
				{
					if (Index < 4) Gradient[Index] = -FVector::DotProduct(FVector::CrossProduct(Axes[Index], Direction), Up);
					ContactGradient += J[Index] * Gradient[Index];
					for (int32 Row = 0; Row < 3; ++Row) Rows[Row] += J[Index] * J[Index][Row];
				}
				const FVector Cofactors[] = {FVector::CrossProduct(Rows[1], Rows[2]),
					FVector::CrossProduct(Rows[2], Rows[0]), FVector::CrossProduct(Rows[0], Rows[1])};
				const FVector Solution = (Cofactors[0] * ContactGradient.X + Cofactors[1] * ContactGradient.Y
					+ Cofactors[2] * ContactGradient.Z) / FVector::DotProduct(Rows[0], Cofactors[0]);
				for (int32 Index = 0; Index < JointCount; ++Index)
					Delta[Index] += 0.1 * SupportAlpha * (Gradient[Index] - FVector::DotProduct(J[Index], Solution));
			}
			else
			{
				double Null[] = {FVector::Triple(J[1], J[2], J[3]), -FVector::Triple(J[0], J[2], J[3]),
					FVector::Triple(J[0], J[1], J[3]), -FVector::Triple(J[0], J[1], J[2])};
				double LengthSquared = 0.0;
				for (double Value : Null) LengthSquared += Value * Value;
				if (LengthSquared > UE_DOUBLE_SMALL_NUMBER)
				{
					const FVector Shin = Lower.TransformVectorNoScale(ShinLocal);
					double Gradient = 0.0;
					for (int32 Index = 0; Index < 4; ++Index)
					{
						Null[Index] /= FMath::Sqrt(LengthSquared);
						Gradient += Null[Index] * FVector::DotProduct(FVector::CrossProduct(Axes[Index], Shin), Up);
					}
					double RestGradient = 0.0;
					for (int32 Index = 0; Index < 4; ++Index) RestGradient += Null[Index] * (RestAngles[Index] - Angles[Index]);
					const double Posture = SupportAlpha > UE_DOUBLE_SMALL_NUMBER && DistSquared < 25.0
						? FMath::Clamp((DesiredShinUp - FVector::DotProduct(Shin, Up)) * Gradient
							/ (Gradient * Gradient + 1.0), -0.035, 0.035) * FMath::Clamp(SupportAlpha, 0.0, 1.0)
						: FMath::Clamp(RestGradient, -0.035, 0.035);
					if (DistSquared <= FMath::Square(Precision) && FMath::Abs(Posture) < 0.0001) break;
					for (int32 Index = 0; Index < 4; ++Index) Delta[Index] += Null[Index] * Posture;
				}
			}
			double MaxDelta = 0.0;
			for (int32 Index = 0; Index < JointCount; ++Index)
				Delta[Index] = FMath::Clamp(Delta[Index], MinStep[Index], MaxStep[Index]);
			for (double Value : Delta) MaxDelta = FMath::Max(MaxDelta, FMath::Abs(Value));
			if (MaxDelta <= UE_DOUBLE_SMALL_NUMBER) break;
			const double Scale = MaxDelta > 0.0 ? FMath::Min(1.0, FMath::DegreesToRadians(12.0) / MaxDelta) : 0.0;
			// Distal first: all axes still refer to the frame in which the Jacobian was evaluated.
			for (int32 Index = JointCount - 1; Index >= 0; --Index)
			{
				if (FMath::Abs(Delta[Index]) <= UE_DOUBLE_SMALL_NUMBER) continue;
				FTransform Joint = Hierarchy->GetGlobalTransformByIndex(Joints[Index], false);
				const FQuat Rotation(Axes[Index], Delta[Index] * Scale);
				Joint.SetTranslation(Origins[Index] + Rotation.RotateVector(Joint.GetLocation() - Origins[Index]));
				Joint.SetRotation((Rotation * Joint.GetRotation()).GetNormalized());
				Hierarchy->SetGlobalTransformByIndex(Joints[Index], Joint, false, true);
			}
			ConstrainLegPose(Hierarchy, Upper, Mid, Knee, Travel);
			Angles = LegAngles(Hierarchy, Upper, Mid, Knee);
			if (Foot)
			{
				SetLocalAxisAngle(Hierarchy, Foot->Ankle, LocalX, FMath::Clamp(ExtractTwistAngle(Hierarchy, Foot->Ankle, LocalX), Foot->AnkleMin, Foot->AnkleMax));
				SetLocalAxisAngle(Hierarchy, Foot->Shin, LocalX, FMath::Clamp(ExtractTwistAngle(Hierarchy, Foot->Shin, LocalX), Foot->ShinMin, Foot->ShinMax));
			}
		}
		const double FinalError = FVector::DistSquared(CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest), Target);
		// Unreachable targets or a singular support pose must not degrade an already planted contact.
		if (FinalError > FMath::Max(BestError, FMath::Square(Precision)))
		{
			for (int32 Index = 0; Index < BoneCount; ++Index) Hierarchy->SetLocalTransformByIndex(Bones[Index], BestPose[Index], false, true);
		}
		double ContactError = FVector::Distance(CurrentRestPoint(Hierarchy, EffectorBone, EffectorRest), Target);
		if (Motion && bTryReference && ContactError > FMath::Max(2.0 * Precision, 1.0))
		{
			// A bounded local solve can get stuck on the wrong fold branch. Check the reference
			// branch, then approach it within the SAME frame budget rather than snapping to it.
			FTransform LocalPose[6];
			for (int32 Index = 0; Index < BoneCount; ++Index) LocalPose[Index] = Hierarchy->GetLocalTransformByIndex(Bones[Index], false);
			ApplyLegAngles(Hierarchy, Upper, Mid, Knee, FVector4d(0.0, 0.0, 0.0, 0.0));
			const FLegMotionLimits FreeHinges{FVector4d(0, 0, 0, 0), UE_DOUBLE_PI, RollTravel, Extra};
			const double ReferenceError = SolveLegToPoint(Hierarchy, Upper, Mid, Knee, EffectorBone, EffectorRest,
				Target, Iterations, Precision, Up, SupportAlpha, Foot, Extra > 0.0 ? &FreeHinges : nullptr, false, PostureBone);
			FVector4d ReferenceAngles = LegAngles(Hierarchy, Upper, Mid, Knee);
			for (int32 Index = 0; Index < BoneCount; ++Index) Hierarchy->SetLocalTransformByIndex(Bones[Index], LocalPose[Index], false, true);
			if (ReferenceError < 0.5 * ContactError)
			{
				for (int32 Index = 0; Index < 4; ++Index)
				{
					const double Step = Motion->JointStep(Index);
					ReferenceAngles[Index] = FMath::Clamp(ReferenceAngles[Index],
						FMath::Max(Travel.Min[Index], Motion->Angles[Index] - Step),
						FMath::Min(Travel.Max[Index], Motion->Angles[Index] + Step));
				}
				ApplyLegAngles(Hierarchy, Upper, Mid, Knee, ReferenceAngles);
				ContactError = SolveLegToPoint(Hierarchy, Upper, Mid, Knee, EffectorBone, EffectorRest,
					Target, Iterations, Precision, Up, SupportAlpha, Foot, Motion, false, PostureBone);
			}
		}
		return ContactError;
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

	static FVector RearTreadSupportLocal(int32 Side, const FTransform& Shoe, const FVector& Up)
	{
		// Lower01's curved tread on SK_MULE_Reviewed, LOD0. Each row gives the half-width
		// and the two profile coordinates. The opposite shoe mirrors the local Z axis.
		static const FVector Profile[] = {
			{13.046, -41.685, 3.398}, {13.042, -28.689, -20.038}, {15.245, -38.724, 7.905},
			{15.226, -41.113, 0.090}, {15.240, -40.750, 5.538}, {15.171, -29.316, -18.651},
			{13.046, -40.344, 6.816}, {15.232, -41.459, 2.542},
			{13.047, -37.474, 9.105}, {15.247, -36.402, 9.035}, {13.046, -41.137, -0.232}};
		FVector Normal = Shoe.GetRotation().UnrotateVector(Up) * Shoe.GetScale3D();
		const double XSign = Normal.X < 0.0 ? 1.0 : -1.0;
		const double ZSign = (Side & 1) ? -1.0 : 1.0;
		Normal.X *= XSign;
		Normal.Z *= ZSign;
		int32 Best = 0;
		double Lowest = FVector::DotProduct(Normal, Profile[0]);
		for (int32 Index = 1; Index < UE_ARRAY_COUNT(Profile); ++Index)
		{
			const double Height = FVector::DotProduct(Normal, Profile[Index]);
			if (Height < Lowest) { Lowest = Height; Best = Index; }
		}
		return Profile[Best] * FVector(XSign, 1.0, ZSign);
	}

	double GetBulldozerRearSoleHeight(int32 Side, const FTransform& Shoe, const FVector& Up)
	{
		return FVector::DotProduct(Shoe.TransformPosition(RearTreadSupportLocal(Side, Shoe, Up)), Up);
	}

	// The right knee can touch before its planted tread during load transfer.
	// Lift the lowest housing edge while conserving the tread contact in all three dimensions.
	static void ClearSupportedRearKnee(URigHierarchy* Hierarchy, int32 Upper, int32 Mid, int32 Knee,
		int32 Ankle, int32 Shin, int32 Foot, const FVector& Up, double Floor)
	{
		static const FVector Rim[] = {{12.019,-129.544,-95.321}, {-12.019,-129.544,-95.321}, {0,-103.681,-95.300}};
		const FTransform Start = Hierarchy->GetGlobalTransformByIndex(Foot, false);
		const FVector SoleLocal = RearTreadSupportLocal(3, Start, Up);
		const FVector Anchor = Start.TransformPosition(SoleLocal);
		const int32 Joint[] = {Upper, Mid, Knee, Ankle, Shin};
		const FVector Axis[] = {PelvisPitchAxis(Hierarchy, Upper), LocalZ, LocalX, LocalX, LocalX};
		// The wrist has room to articulate while loaded. Keep the proximal bearings quiet.
		constexpr double Mobility[] = {1.8, 1.4, 1.4, 7.0, 12.0};
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			const FTransform Housing = Hierarchy->GetGlobalTransformByIndex(Knee, false);
			FVector Edge = Housing.TransformPosition(Rim[0]);
			for (int32 I = 1; I < UE_ARRAY_COUNT(Rim); ++I)
			{
				const FVector Point = Housing.TransformPosition(Rim[I]);
				if (FVector::DotProduct(Up, Point - Edge) < 0.0) Edge = Point;
			}
			const double Lift = FMath::Max(0.0, Floor + 0.8 - FVector::DotProduct(Up, Edge));
			const FVector Sole = Hierarchy->GetGlobalTransformByIndex(Foot, false).TransformPosition(SoleLocal);
			if (Lift < 0.03 && Sole.Equals(Anchor, 0.03)) break;
			FVector4d Columns[5];
			FMatrix44d Gram = FMatrix44d::Identity; // Damped least squares for the four contact constraints.
			for (int32 J = 0; J < UE_ARRAY_COUNT(Joint); ++J)
			{
				const FTransform Pivot = Hierarchy->GetGlobalTransformByIndex(Joint[J], false);
				const FVector Bearing = Pivot.GetRotation().RotateVector(Axis[J]);
				const FVector AtSole = FVector::CrossProduct(Bearing, Sole - Pivot.GetLocation());
				const double AtEdge = J <= 2 ? FVector::DotProduct(Up, FVector::CrossProduct(Bearing, Edge - Pivot.GetLocation())) : 0.0;
				Columns[J] = FVector4d(AtSole, AtEdge) * Mobility[J];
				for (int32 Row = 0; Row < 4; ++Row)
					for (int32 Col = 0; Col < 4; ++Col)
						Gram.M[Row][Col] += Columns[J][Row] * Columns[J][Col];
			}
			const FVector4d Force = Gram.Inverse().TransformFVector4(FVector4d(Anchor - Sole, Lift));
			for (int32 J = UE_ARRAY_COUNT(Joint) - 1; J >= 0; --J)
			{
				const double Angle = FMath::Clamp(Dot4(Columns[J], Force) * Mobility[J], -0.20, 0.20);
				FTransform Local = Hierarchy->GetLocalTransformByIndex(Joint[J], false);
				Local.SetRotation((Local.GetRotation() * FQuat(Axis[J], Angle)).GetNormalized());
				Hierarchy->SetLocalTransformByIndex(Joint[J], Local, false, true);
			}
		}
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

	FVector GetBulldozerToeTip(const int32 FrontFootIndex)
	{
		// Preserve both asymmetric arms from the captured Blender reference.
		return FrontFootIndex == 0 ? FVector(-205.659805, 130.147919, 51.309435) : FVector(218.735687, 142.320084, 160.987244);
	}

	FVector GetFrontShoulderPivotRest(const int32 FrontFootIndex)
	{
		// Centers of the 32-vertex circular shoulder rim, Blender (x,-y,z) -> rig space.
		return FrontFootIndex == 0 ? FVector(75.744719, 62.628688, 218.234397)
			: FVector(-75.744784, 62.628716, 218.234469);
	}

	FVector GetFrontShoulderAxisRest(const int32 FrontFootIndex)
	{
		return (FrontFootIndex == 0 ? FVector(0.940852339, -0.338729119, -0.007711054)
			: FVector(0.940852301, 0.338729227, 0.007710893)).GetSafeNormal();
	}

	FVector GetFrontHousingPivotRest(const int32 FrontFootIndex)
	{
		return FrontFootIndex == 0 ? FVector(131.269533, 83.542250, 267.676422)
			: FVector(-131.269539, 83.542270, 267.676483);
	}

	FVector GetFrontHousingAxisRest(const int32 FrontFootIndex)
	{
		return (FrontFootIndex == 0 ? FVector(0.209444604, 0.584861776, 0.783625970)
			: FVector(-0.209444604, 0.584861806, 0.783625948)).GetSafeNormal();
	}

	FVector GetFrontSteeringPivotRest(const int32 FrontFootIndex)
	{
		return FrontFootIndex == 0 ? FVector(118.076181, 46.489578, 217.547395)
			: FVector(-118.076248, 46.489611, 217.547473);
	}

	FVector GetFrontSteeringAxisRest(const int32 FrontFootIndex)
	{
		return (FrontFootIndex == 0 ? FVector(0.279579667, 0.735024150, -0.617717337)
			: FVector(-0.279579342, 0.735024568, -0.617716987)).GetSafeNormal();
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

	void SeedJumpLegs(URigHierarchy& Hierarchy, const USkeletalMeshComponent& Mesh)
	{
		const TArray<FTransform>& Bones = Mesh.GetComponentSpaceTransforms();
		auto CopyLocal = [&](const FRigElementKey& Key)
		{
			const FRigElementKey Parent = Hierarchy.GetFirstParent(Key);
			const int32 JointIndex = Mesh.GetBoneIndex(Key.Name);
			const int32 ParentIndex = Mesh.GetBoneIndex(Parent.Name);
			if (Bones.IsValidIndex(JointIndex) && Bones.IsValidIndex(ParentIndex))
				Hierarchy.SetLocalTransform(Key, Bones[JointIndex].GetRelativeTransform(Bones[ParentIndex]));
		};
		for (int32 Leg = 0; Leg < LegCount; ++Leg)
		{
			const FRigElementKey* Keys = MechanismKeys().GetData() + LegSlotsStart + Leg * LegSlotCount;
			CopyLocal(Keys[Upper]);
			if (Leg < 2) CopyLocal(Hierarchy.GetFirstParent(Keys[Mid]));
			for (const ELegSlot Slot : {Mid, Lower00, Lower08, Lower03}) CopyLocal(Keys[Slot]);
		}
	}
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
	if (!bTopologyChecked || Topology != CheckedTopologyVersion || ElementIndices.Num() != ElementSlotCount || LegPoses.Num() != LegCount)
	{
		LooseAnkle.bInitialized = LooseCylinder.bInitialized = false;
		LegPoses.Init(FTerMuleLegPoseState(), LegCount);
		bDrivingJumpExtension = false;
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
	double HingeX[LegCount][HingeCount];
	for (int32 SideIndex = 0; SideIndex < LegCount; ++SideIndex)
	{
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

	// The last part of the planted stroke may fall between rig evaluations. Keep the
	// same hinge budget across toe-off until the airborne feet actually start folding.
	bDrivingJumpExtension = LeapTuck == FRigUnit_MuleGait::JumpBrace || (bDrivingJumpExtension && LeapTuck == 0.0);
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

			FTerMuleLegPoseState& Pose = LegPoses[SideIndex];
			const bool bBroken = (BrokenLegMask & (1 << SideIndex)) != 0;
			const int32 SteeringBone = FrontSteeringBone(Hierarchy, UpperBone, MidBone);
			const bool bJumpReturn = LeapTuck == FRigUnit_MuleGait::BakedJumpReturn;
			if (bJumpReturn)
			{
				// The pre-solve callback supplied the local hinges from the last visible clip pose.
				if (SteeringBone == INDEX_NONE)
				{
					// On the displayed hind leg the neck roll lives on Mid. The solver expects
					// pure yaw there and carries that roll on the knee until PresentLegRoll.
					FVector4d Angles = LegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone);
					const FTransform RestMid = Hierarchy->GetGlobalTransformByIndex(MidBone, true);
					const FVector RollAxis = RestMid.InverseTransformPosition(
						Hierarchy->GetGlobalTransformByIndex(Lower00Bone, true).GetLocation()).GetSafeNormal();
					const FQuat Local = Hierarchy->GetLocalTransformByIndex(MidBone, true).GetRotation().Inverse()
						* Hierarchy->GetLocalTransformByIndex(MidBone, false).GetRotation();
					const FQuat Roll = FQuat(LocalZ, -Angles[1]) * Local;
					Angles[2] = FMath::UnwindRadians(2.0 * FMath::Atan2(
						FVector::DotProduct(FVector(Roll.X, Roll.Y, Roll.Z), RollAxis), Roll.W));
					ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, Angles);
				}
				Pose.UpperRotation = Hierarchy->GetLocalTransformByIndex(UpperBone, false).GetRotation();
				Pose.MidRotation = Hierarchy->GetLocalTransformByIndex(MidBone, false).GetRotation();
				Pose.KneeRotation = Hierarchy->GetLocalTransformByIndex(Lower00Bone, false).GetRotation();
				if (SteeringBone != INDEX_NONE) Pose.SteeringRotation = Hierarchy->GetLocalTransformByIndex(SteeringBone, false).GetRotation();
				Pose.AnkleOffset = InputAngle(SideIndex, Lower08);
				Pose.ShinOffset = InputAngle(SideIndex, Lower03);
				HingeX[SideIndex][Lower08 - FirstHinge] = HingeX[SideIndex][Lower03 - FirstHinge] = 0.0;
				Pose.bInitialized = true;
				Pose.bFootTips = bTargetsAreFootTips;
				Pose.bBroken = bBroken;
			}
			const bool bHasPose = Pose.bInitialized;
			if (Pose.bRearDrivePlant && (RearSlidePose >= 0.0 || bBroken)) Pose.bRearDrivePlant = false;
			const bool bHasFootPose = bHasPose && Pose.bBroken == bBroken && Pose.bFootTips == bTargetsAreFootTips;
			const bool bHasSteering = SteeringBone != INDEX_NONE;
			const int32 PoweredJointCount = bHasSteering ? 4 : 3;
			const int32 PoweredJoints[] = {UpperBone, MidBone, Lower00Bone, SteeringBone};
			const FQuat ReferencePose[] = {
				bHasPose ? Pose.UpperRotation : Hierarchy->GetLocalTransformByIndex(UpperBone, true).GetRotation(),
				bHasPose ? Pose.MidRotation : Hierarchy->GetLocalTransformByIndex(MidBone, true).GetRotation(),
				bHasPose ? Pose.KneeRotation : Hierarchy->GetLocalTransformByIndex(Lower00Bone, true).GetRotation(),
				bHasSteering ? (bHasPose ? Pose.SteeringRotation : Hierarchy->GetLocalTransformByIndex(SteeringBone, true).GetRotation()) : FQuat::Identity};
			if (!bHasFootPose) Pose.AnkleOffset = Pose.ShinOffset = 0.0;
			// Reuse the whole constrained solution. Resetting even one joint can select a different
			// fold branch although the foot goal and the remaining joints barely moved.
			for (int32 Index = 0; Index < PoweredJointCount; ++Index)
			{
				FTransform Local = Hierarchy->GetLocalTransformByIndex(PoweredJoints[Index], true);
				Local.SetRotation(ReferencePose[Index]);
				Hierarchy->SetLocalTransformByIndex(PoweredJoints[Index], Local, false, true);
			}
			// Cached rotations also need the matching offset around the physical wheel center.
			SetPelvisPitchAngle(Hierarchy, UpperBone, ExtractTwistAngle(Hierarchy, UpperBone, PelvisPitchAxis(Hierarchy, UpperBone)));
			// Solve inside this angular budget; interpolating completed transforms would break axes/contact.
			const FLegTravel& NormalTravel = SideIndex < 2 ? FrontTravel : RearTravel;
			ConstrainLegPose(Hierarchy, UpperBone, MidBone, Lower00Bone, bHasSteering ? FrontTravelEnvelope : NormalTravel, true);
			const FVector4d CurrentAngles = LegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone);
			const bool bRecovery = bHasSteering && !bBroken && FrontRecoveryProgress >= 0.0;
			const double RearStep = SideIndex == 2 ? FrontRecoveryProgress / RightPlant : (FrontRecoveryProgress - LeftRelease) / (0.90 - LeftRelease);
			const bool bRearRecovery = SideIndex >= 2 && !bBroken && FrontRecoveryProgress >= 0.0;
			const double SlideWeight = SideIndex >= 2 && !bBroken ? (bRearRecovery ? 1.0 - FMath::SmoothStep(0.0, 1.0, RearStep) : FMath::Clamp(RearSlidePose, 0.0, 1.0)) : 0.0;
			// Keep solving the planted leg as the chassis rises, including the final upright frame.
			const bool bRearSlide = SlideWeight > 0.0 || SlideWeight < Pose.RearSlideWeight || bRearRecovery;
			const bool bRecoveryPlant = bRecovery && GetBulldozerRecoveryStep(SideIndex, FrontRecoveryProgress) >= 1.0;
			const bool bLeftRearPlanted = SideIndex == 2 && FrontRecoveryProgress >= RightPlant;
			// Keep the rear knees on a continuous fold from the left-arm landing through replant.
			const bool bSweepRearCatch = SideIndex >= 2 && !bBroken && SweepTime > Sweep::StrikeEnd;
			const double JointStep = FMath::DegreesToRadians(bRecoveryPlant || bLeftRearPlanted || bSweepRearCatch ? 150.0 : 720.0) * FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, 0.1);
			const bool bRecoveryStanding = bRecovery && FrontRecoveryProgress >= 1.0;
			const double BarWeight = bHasSteering && !bBroken && !bRecoveryStanding ? FMath::Clamp(FrontBarPose, 0.0, 1.0) : 0.0;
			const double LiftWeight = bHasSteering && !bBroken && !bRecovery ? FMath::Clamp(FrontBarLiftPose, 0.0, 1.0 - BarWeight) : 0.0;
			if (FMath::Max(BarWeight, LiftWeight) > 0.0 && FMath::Max(Pose.FrontBarWeight, Pose.FrontLiftWeight) <= 0.0)
			{
				Pose.ReturnAngles = CurrentAngles;
				Pose.ReturnAnkleOffset = Pose.AnkleOffset;
				Pose.ReturnShinOffset = Pose.ShinOffset;
				Pose.FrontPlantHeight = InputTargets[SideIndex].GetLocation().Z;
			}
			// During an interrupted release, follow the interpolated toe target all the way into the incoming pose.
			const bool bUnfolding = BarWeight < Pose.FrontBarWeight || (BarWeight == 0.0 && LiftWeight < Pose.FrontLiftWeight);
			const double RecoveryTravel = bRecovery ? 1.0 - FMath::SmoothStep(LeftRelease, 1.0, FrontRecoveryProgress) : BarWeight;
			const bool bDriveSweep = SideIndex == 0 && bHasSteering && !bBroken && SweepTime >= Sweep::RaiseLeft && SweepTime < Sweep::LeftDescent;
			if (bDriveSweep && !Pose.bDrivingSweepArm)
			{
				Pose.ReturnAngles = CurrentAngles;
				Pose.ReturnAnkleOffset = Pose.AnkleOffset;
				Pose.ReturnShinOffset = Pose.ShinOffset;
			}
			Pose.bDrivingSweepArm = bDriveSweep;
			const double SweepTravel = SideIndex == 0 && SweepTime >= Sweep::RaiseLeft ? 1.0 - FMath::SmoothStep(Sweep::LeftReplant, Sweep::LeftPlanted, SweepTime) : 0.0;
			const double DesiredRollTravel = LegTravel[2] + (SideIndex < 2 ? FMath::DegreesToRadians(90.0) * FMath::Max(RecoveryTravel, SweepTravel) : 0.0);
			// Cancellation/recovery returns an extended attack bearing within the same per-frame budget.
			const bool bPlantFront = bHasSteering && !bBroken && StompClosure <= -1.0;
			const double HipOvertravel = FMath::Max(NormalTravel.Min.X - CurrentAngles.X, CurrentAngles.X - NormalTravel.Max.X);
			const double Overtravel = FMath::Max(HipOvertravel, FMath::Abs(CurrentAngles[3]) - LegTravel[3]);
			const double Allowance = bPlantFront ? PlantHingeAllowance : FMath::Clamp(Overtravel - JointStep, 0.0, PlantHingeAllowance);
			const bool bLimitSpeed = bHasPose && ExecuteContext.GetDeltaTime() > 0.0;
			// Drive through the pitch hinges. At full extension a fast lateral swivel can change fold branches.
			const bool bDriveThroughSole = (bPlantFront && -1.0 - StompClosure < HeavyPlant::Apex)
				|| (!bBroken && bDrivingJumpExtension);
			const bool bRearLiftSupport = SideIndex >= 2 && !bBroken && RearSlidePose == -1.0
				&& FrontBarLiftPose > 0.0 && (FrontBarPose == 0.0 || FrontBarLiftPose + FrontBarPose < 1.0 - UE_SMALL_NUMBER);
			// Rear steering and housing roll follow the load slowly while the pitch hinges extend.
			const double SideStep = bRearLiftSupport ? JointStep * (180.0 / 720.0)
				: bDriveThroughSole && bLimitSpeed ? JointStep * (450.0 / 720.0) : UE_DOUBLE_PI;
			// The final jump push can raise the chassis over half a meter in one frame.
			// Let the pitch hinges follow the planted sole while still limiting lateral swivel.
			const double HingeStep = bDrivingJumpExtension && !bBroken ? 4.0 * JointStep : (bDriveThroughSole ? 2.0 * JointStep : JointStep);
			const FLegMotionLimits MotionLimits{CurrentAngles, bLimitSpeed ? HingeStep : UE_DOUBLE_PI,
				FMath::Max(DesiredRollTravel, FMath::Abs(CurrentAngles[2]) - JointStep), Allowance, SideStep};
			// A zero-time editor pose evaluation still has to respond to edited foot controls.
			const FLegMotionLimits* Motion = bLimitSpeed ? &MotionLimits : nullptr;
			auto SavePose = [&]()
			{
				Pose.UpperRotation = Hierarchy->GetLocalTransformByIndex(UpperBone, false).GetRotation();
				Pose.MidRotation = Hierarchy->GetLocalTransformByIndex(MidBone, false).GetRotation();
				Pose.KneeRotation = Hierarchy->GetLocalTransformByIndex(Lower00Bone, false).GetRotation();
				if (bHasSteering) Pose.SteeringRotation = Hierarchy->GetLocalTransformByIndex(SteeringBone, false).GetRotation();
				Pose.bBroken = bBroken;
				Pose.bFootTips = bTargetsAreFootTips;
				Pose.bInitialized = true;
				Pose.FrontBarWeight = BarWeight;
				Pose.FrontLiftWeight = LiftWeight;
				Pose.RecoveryStep = bRecovery ? GetBulldozerRecoveryStep(SideIndex, FrontRecoveryProgress) : -1.0;
				Pose.RearSlideWeight = SlideWeight;
			};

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
				if (bUnfolding && !bRecovery && !bBroken)
					TargetTransform.AddToTranslation(Pose.BulldozerToeOffset * (BarWeight + LiftWeight));
				// Blend the displayed contacts into the incoming pose, including a mine flinch which raises both arms.
				if (ComboLandingProgress < 1.0 && bHasFootPose && bTargetsAreFootTips && !bBroken && !bRecovery && !bRearSlide)
				{
					const FVector From = ExecuteContext.GetToWorldSpaceTransform().InverseTransformPosition(Pose.ComboTipWorld);
					TargetTransform.SetLocation(FMath::Lerp(From, TargetTransform.GetLocation(), FMath::SmoothStep(0.0, 1.0, ComboLandingProgress)));
				}
				if (SweepTime >= 0.0 && bTargetsAreFootTips && !bBroken)
				{
					FVector Tip = Sweep::Foot(SideIndex, SweepTime, TargetTransform.GetLocation());
					if (SideIndex != 0)
					{
						const FTransform ToWorld = ExecuteContext.GetToWorldSpaceTransform();
						if (SweepTime <= Sweep::Launch || !Pose.bHasSweepAnchor)
						{
							Pose.SweepAnchorWorld = ToWorld.TransformPosition(Tip);
							Pose.bHasSweepAnchor = true;
						}
						else if (SweepTime < Sweep::Launch + 0.23)
						{
							// The rear feet finish their drive first. The planted right arm is the last pivot.
							const double Free = SideIndex == 1
								? FMath::SmoothStep(Sweep::Launch + 0.105, Sweep::Launch + 0.23, SweepTime)
								: FMath::SmoothStep(Sweep::Launch, Sweep::Launch + 0.12, SweepTime);
							Tip = FMath::Lerp(ToWorld.InverseTransformPosition(Pose.SweepAnchorWorld), Tip, Free);
						}
						else if (SideIndex == 1 && SweepTime >= Sweep::Crash && SweepTime < Sweep::RightPlanted)
						{
							FVector WorldTip = ToWorld.TransformPosition(Tip);
							if (SweepTime < Sweep::BrakeContact)
							{
								Pose.SweepAnchorWorld = WorldTip;
							}
							else
							{
								// As the toe digs in, reduce its travel per cm of hull movement from one to zero.
								// Use the actual displacement so a blocked lunge cannot pull the foot backwards.
								const FVector Drag = (WorldTip - Pose.SweepAnchorWorld) * FVector(1, 1, 0);
								const double Distance = Drag.Size();
								constexpr double BiteDistance = 58.0;
								const double Grip = Distance <= BiteDistance ? 0.5 * Distance / BiteDistance : 1.0 - 0.5 * BiteDistance / Distance;
								WorldTip -= Drag * Grip * (1.0 - Sweep::RightRecoveryStep(SweepTime));
								Tip = ToWorld.InverseTransformPosition(WorldTip);
							}
						}
					}
					else if (Pose.bHasSweepAnchor && SweepTime >= Sweep::LeftReplant)
					{
						const double Step = FMath::SmoothStep(Sweep::LeftReplant, Sweep::LeftPlanted, SweepTime);
						const FTransform ToWorld = ExecuteContext.GetToWorldSpaceTransform();
						Tip = FMath::Lerp(ToWorld.InverseTransformPosition(Pose.SweepAnchorWorld), Tip, Step)
							+ FVector::UpVector * (60.0 * 4.0 * Step * (1.0 - Step));
					}
					TargetTransform.SetLocation(Tip);
				}
				else Pose.bHasSweepAnchor = false;
				if ((SideIndex == 2 && RearKickOffset.Z > 0.0) || (SideIndex == 3 && RearKickOffset.Z < 0.0))
				{
					const double Lift = FMath::Abs(RearKickOffset.Z);
					const FVector WalkingToe = TargetTransform.GetLocation();
					FVector Neutral = GetToeTipRest(SideIndex);
					Neutral.Z = WalkingToe.Z;
					TargetTransform.SetLocation(FMath::Lerp(WalkingToe, Neutral, FMath::SmoothStep(0.0, 76.0, Lift))
						+ FVector(RearKickOffset.X, RearKickOffset.Y, Lift));
				}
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
				const double AnkleSeed = SideIndex == 1 && bHasFootPose ? Pose.PassiveAnkleAngle : 0.0;
				SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, AnkleSeed);
				const FVector Up = ExecuteContext.GetToWorldSpaceTransform().InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
				// Upright support is secondary to contact and must not spend the whole frame's
				// angular budget on every solver iteration. Warm-starting carries this progress forward.
				const double SupportBlend = BrokenSupportAlpha * (1.0 - FMath::Exp(-8.0 * FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, 0.1)));
				MaxLegError = FMath::Max(MaxLegError, SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone,
					Lower08Bone, GetStumpContactRest(SideIndex), TargetTransform.GetLocation(), Iterations, Precision, Up, SupportBlend, nullptr, Motion));
				if (SideIndex == 1)
				{
					FTransform PoweredPose[4];
					for (int32 Index = 0; Index < PoweredJointCount; ++Index)
						PoweredPose[Index] = Hierarchy->GetLocalTransformByIndex(PoweredJoints[Index], false);
					const double PoweredError = FVector::Distance(CurrentRestPoint(Hierarchy, Lower08Bone, GetStumpContactRest(SideIndex)), TargetTransform.GetLocation());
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
					// The passive ankle also carries the cut end. Reconcile contact after it moves,
					// using the powered joints; do not lock or undo the loose part's hinge angle.
					const double LooseError = SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone,
						Lower08Bone, GetStumpContactRest(SideIndex), TargetTransform.GetLocation(), Iterations, Precision, FVector::UpVector, 0.0, nullptr, Motion);
					if (LooseError > FMath::Max(Precision, PoweredError))
					{
						// A ground-bearing cut end limits the passive hinge as well as the floor does.
						// Reject an unattainable swing instead of tearing the contact off the ground.
						for (int32 Index = 0; Index < PoweredJointCount; ++Index)
							Hierarchy->SetLocalTransformByIndex(PoweredJoints[Index], PoweredPose[Index], false, true);
						LooseAnkle.Angle = AnkleSeed;
						LooseAnkle.Speed = 0.0;
						SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, AnkleSeed);
						SetLocalAxisAngle(Hierarchy, LegElement(SideIndex, Lower06), LocalX, AnkleSeed);
					}
					else MaxLegError = FMath::Max(MaxLegError, LooseError);
				}

				Pose.PassiveAnkleAngle = ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX);
				SavePose();
				PresentLegRoll(Hierarchy, UpperBone, MidBone, Lower00Bone);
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
			double Angle01 = InputAngle(SideIndex, Lower01);
			if (SideIndex == 0 && SweepTime >= Sweep::LeftReplant && SweepTime < Sweep::LeftPlanted)
				Angle01 = FMath::Lerp(Sweep::LeftWristAngles(Sweep::LeftReplant).Z, Angle01, FMath::SmoothStep(Sweep::LeftReplant, Sweep::LeftPlanted, SweepTime));
			auto ApplyFootAngles = [&]()
			{
				SetLocalAxisAngle(Hierarchy, Lower08Bone, LocalX, FMath::Clamp(Angle08, Lower08Min, Lower08Max));
				SetLocalAxisAngle(Hierarchy, Lower05Bone, LocalX, Angle05);
				SetLocalAxisAngle(Hierarchy, Lower04Bone, LocalX, Angle04);
				SetLocalAxisAngle(Hierarchy, Lower03Bone, LocalX, Angle03);
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, Angle01);
			};
			auto RecoveryEndpoint = [&](const FTransform& EndPresentation, const FVector2D& Foot)
			{
				// Evaluate a standing waypoint once; restore the body before animating the real leg.
				const int32 BodyIndex = Hierarchy->GetIndex(Bone(TEXT("Body_008")));
				const FTransform Body = Hierarchy->GetGlobalTransformByIndex(BodyIndex, false);
				const FTransform Presentation = FrontRecoveryProgress >= 0.0
					? GetBulldozerBodyPose(GetBulldozerRecoveryPose(FrontRecoveryProgress)) : FTransform::Identity;
				FTransform EndBody = Body;
				EndBody.SetRotation((EndPresentation.GetRotation() * Presentation.GetRotation().Inverse() * Body.GetRotation()).GetNormalized());
				EndBody.AddToTranslation(EndPresentation.GetLocation() - Presentation.GetLocation());
				Hierarchy->SetGlobalTransformByIndex(BodyIndex, EndBody, false, true);
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, FVector4d(0, 0, 0, 0));
				Angle08 = Foot.X; Angle03 = Foot.Y; Angle05 = Angle04 = 0.0;
				ApplyFootAngles();
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, 0.0);
				SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, GetToeTipRest(SideIndex),
					TargetTransform.GetLocation(), Iterations, Precision, FVector::UpVector, 0.0, nullptr, nullptr, false);
				const FVector4d Result = LegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone);
				Hierarchy->SetGlobalTransformByIndex(BodyIndex, Body, false, true);
				return Result;
			};

			if (!bTargetsAreFootTips)
			{
				ApplyFootAngles();
				MaxLegError = FMath::Max(
					MaxLegError,
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower08Bone,
						Hierarchy->GetGlobalTransformByIndex(Lower08Bone, true).GetLocation(), TargetTransform.GetLocation(), Iterations, Precision, FVector::UpVector, 0.0, nullptr, Motion));
			}
			else if (bRearSlide)
			{
				if (SlideWeight > 0.0 && Pose.RearSlideWeight <= 0.0)
				{
					Pose.ReturnAngles = CurrentAngles;
					Pose.RearSlideStartRotation = Hierarchy->GetLocalTransformByIndex(UpperBone, false).GetRotation();
					Pose.ReturnAnkleOffset = Pose.AnkleOffset; Pose.ReturnShinOffset = Pose.ShinOffset;
					Pose.bRearSlideReturning = false;
				}
				if (SlideWeight < Pose.RearSlideWeight && !Pose.bRearSlideReturning)
				{
					Pose.RecoveryEndAngles = FVector4d(0, 0, 0, 0);
					Pose.bRearSlideReturning = true;
				}
				const FVector4d Support = Pose.bRearSlideReturning ? FVector4d(Pose.RecoveryEndAngles) : FVector4d(Pose.ReturnAngles);
				// The eased keyframe curve already bounds speed. Reapplying the walking solver's
				// frame budget to these FK keys can keep the stretched pose from reaching its endpoint.
				const bool bRecoverRear = bRearRecovery && bHasFootPose;
				const double Remaining = Pose.RearSlideWeight > UE_SMALL_NUMBER
					? FMath::Clamp(SlideWeight / Pose.RearSlideWeight, 0.0, 1.0) : 0.0;
				const FVector4d Angles = bRecoverRear ? CurrentAngles : FMath::Lerp(Support, GetBulldozerSlideRearAngles(SideIndex - 2), SlideWeight);
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, Angles);
				// Blender's rear Upper control uses its local axle; ordinary walking uses rig X.
				// Preserve the authored rotation without changing the walking solver's axis.
				const FQuat RestUpper = Hierarchy->GetLocalTransformByIndex(UpperBone, true).GetRotation();
				const FQuat SupportUpper = Pose.bRearSlideReturning
					? RestUpper * FQuat(PelvisPitchAxis(Hierarchy, UpperBone), Support[0]) : Pose.RearSlideStartRotation;
				FTransform UpperLocal = Hierarchy->GetLocalTransformByIndex(UpperBone, true);
				if (bRecoverRear)
				{
					const FQuat WalkingHip = RestUpper * FQuat(PelvisPitchAxis(Hierarchy, UpperBone), CurrentAngles[0]);
					UpperLocal.SetRotation(FQuat::Slerp(WalkingHip, Pose.UpperRotation, Remaining).GetNormalized());
				}
				else UpperLocal.SetRotation(FQuat::Slerp(SupportUpper,
					RestUpper * FQuat(LocalX, GetBulldozerSlideRearAngles(SideIndex - 2)[0]), SlideWeight).GetNormalized());
				Hierarchy->SetTransform(Hierarchy->Get<FRigTransformElement>(UpperBone), UpperLocal,
					ERigTransformType::CurrentLocal, true, false, true);
				const FVector2D SupportFoot = Pose.bRearSlideReturning ? FVector2D::ZeroVector : FVector2D(Pose.ReturnAnkleOffset, Pose.ReturnShinOffset);
				const FVector2D Foot = bRecoverRear ? FVector2D(Pose.AnkleOffset, Pose.ShinOffset) * (RearStep >= 1.0 ? 1.0 : Remaining)
					: FMath::Lerp(SupportFoot, GetBulldozerFootAngles(SideIndex - 2), SlideWeight);
				Pose.AnkleOffset = Foot.X;
				Pose.ShinOffset = Foot.Y;
				Angle08 = Pose.AnkleOffset; Angle03 = Pose.ShinOffset; Angle05 = Angle04 = 0.0;
				ApplyFootAngles();
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, 0.0);
				if (FrontRecoveryProgress >= 0.0)
				{
					// Draw each trailing foot underneath the chassis on its own lifted recovery step.
					const FVector Contact = InputTargets[SideIndex].GetLocation();
					// A recovering knee is nearly straight. Dampen the steering solve and let the
					// ankle share the toe correction instead of reversing the housing between frames.
					const double Dt = FMath::Clamp(ExecuteContext.GetDeltaTime(), 0.0, 0.1);
					const FLegMotionLimits RearMotion{CurrentAngles, FMath::DegreesToRadians(250.0) * Dt,
						LegTravel[2], 0.0, FMath::DegreesToRadians(150.0) * Dt, 900.0};
					const double FootStep = FMath::DegreesToRadians(100.0) * Dt;
					const double ShinLimit = FMath::DegreesToRadians(MaxShinCorrection);
					const double Stand = 1.0 - FMath::SmoothStep(0.58, 1.0, FrontRecoveryProgress);
					const FFootContactLimits RearFoot{Lower08Bone, Lower03Bone,
						FMath::Clamp(Foot.X - FootStep, Lower08Min * Stand, Lower08Max * Stand), FMath::Clamp(Foot.X + FootStep, Lower08Min * Stand, Lower08Max * Stand),
						FMath::Clamp(Foot.Y - FootStep, -ShinLimit * Stand, ShinLimit * Stand), FMath::Clamp(Foot.Y + FootStep, -ShinLimit * Stand, ShinLimit * Stand)};
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone,
						GetToeTipRest(SideIndex), Contact, Iterations, Precision, FVector::UpVector, 0.0, &RearFoot,
						bRecoverRear && Motion ? &RearMotion : nullptr, false, INDEX_NONE, false,
						CurrentAngles * (1.0 - FMath::SmoothStep(0.55, 1.0, RearStep)));
				}

				else if (Pose.bRearSlideReturning)
				{
					// Ease from the last rendered rear shoe into the flinch or gait target,
					// including the final zero-weight frame of an interrupted slide.
					const FVector Goal = InputTargets[SideIndex].GetLocation() + Pose.BulldozerToeOffset * SlideWeight;
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, GetToeTipRest(SideIndex),
						Goal, Iterations, Precision, FVector::UpVector, 0.0, nullptr, nullptr, false);
				}

				TargetTransform.SetLocation(CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)));
				if (bHasFootControl) Hierarchy->SetGlobalTransformByIndex(FootControlElement, TargetTransform, false, true);
			}
			else if (bRecovery && !bRecoveryStanding)
			{
				const double Step = GetBulldozerRecoveryStep(SideIndex, FrontRecoveryProgress);
				const double Blend = Step * Step * Step * (Step * (Step * 6.0 - 15.0) + 10.0);
				if (Step > 0.0 && Pose.RecoveryStep <= 0.0)
				{
					Pose.ReturnAngles = CurrentAngles;
					Pose.ReturnAnkleOffset = Pose.AnkleOffset;
					Pose.ReturnShinOffset = Pose.ShinOffset;
					const FTransform Support = SideIndex == 0 ? FTransform::Identity : GetBulldozerBodyPose(GetBulldozerRecoveryPose(RightPlant));
					Pose.RecoveryEndAngles = RecoveryEndpoint(Support, SideIndex == 0 ? FVector2D::ZeroVector : GetBulldozerRecoveryFootAngles(SideIndex));
				}
				FVector4d Angles = Step > 0.0 ? FVector4d(Pose.ReturnAngles) : GetBulldozerJointAngles(SideIndex);
				if (SideIndex == 0 && Step <= 0.0)
				{
					const double Load = FMath::Clamp(FrontRecoveryProgress / RightPlant, 0.0, 1.0);
					Angles[0] -= LeftBraceAngle * Load * Load * Load * (Load * (6.0 * Load - 15.0) + 10.0);
				}
				const double ShoulderLift = FMath::DegreesToRadians(35.0) * FMath::Square(FMath::Sin(UE_DOUBLE_PI * Step));
				const double Swing = FMath::Square(4.0 * Step * (1.0 - Step));
				// Unthread the right housing first, then carry the left shoe around
				// the planted right arm in one arc before taking its weight.
				const FVector4d ClearAngles = SideIndex == 0 ? FVector4d(-21.0, 0.0, 19.0, 2.6)
					: FVector4d(0.0, -20.0 - 4.0 * FMath::Exp(-FMath::Square((Step - 0.29) / 0.20)), 0.0, -2.5);
				const FVector4d Planted = Pose.RecoveryEndAngles;
				Angles = FMath::Lerp(Angles, Planted, Blend) + ClearAngles * (FMath::DegreesToRadians(1.0) * Swing);
				Angles[0] += ShoulderLift;
				if (SideIndex == 1)
				{
					// Clear the stationary left wrist before steering the upper housing out.
					const double Exit = 4.0 * Step * (1.0 - Step) * FMath::Exp(-FMath::Square((Step - 0.045) / 0.082));
					Angles[0] += FMath::DegreesToRadians(60.0) * Exit;
				}
				for (int32 Index = 0; Index < 4; ++Index)
				{
					if (Step >= 1.0 && Pose.RecoveryStep >= 1.0) Angles[Index] = CurrentAngles[Index];
					if (Motion) Angles[Index] = FMath::Clamp(Angles[Index], CurrentAngles[Index] - JointStep, CurrentAngles[Index] + JointStep);
				}
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, Angles);
				const FVector2D GlideWrist = GetBulldozerFootAngles(SideIndex);
				const FVector2D StartFoot = Step > 0.0 ? FVector2D(Pose.ReturnAnkleOffset, Pose.ReturnShinOffset) : GlideWrist;
				FVector2D EndFoot = SideIndex == 0 ? FVector2D::ZeroVector : GetBulldozerRecoveryFootAngles(SideIndex);
				if (SideIndex == 1 && Step >= 1.0) EndFoot *= 1.0 - FMath::SmoothStep(LeftRelease, 1.0, FrontRecoveryProgress);
				const FVector2D Foot = FMath::Lerp(StartFoot, EndFoot, Blend);
				Pose.AnkleOffset = Motion ? FMath::Clamp(Foot.X, Pose.AnkleOffset - JointStep, Pose.AnkleOffset + JointStep) : Foot.X;
				Pose.ShinOffset = Motion ? FMath::Clamp(Foot.Y, Pose.ShinOffset - JointStep, Pose.ShinOffset + JointStep) : Foot.Y;
				Angle08 = Pose.AnkleOffset; Angle03 = Pose.ShinOffset;
				Angle05 = Angle04 = 0.0;
				ApplyFootAngles();
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, 0.0);
				if (Step >= 1.0)
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, GetToeTipRest(SideIndex),
						TargetTransform.GetLocation(), Iterations, Precision, FVector::UpVector, 0.0, nullptr, Motion, false);
				else
				{
					// A swing is a single continuous hinge animation, not a second Cartesian solve.
					TargetTransform.SetLocation(CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)));
					if (bHasFootControl) Hierarchy->SetGlobalTransformByIndex(FootControlElement, TargetTransform, false, true);
				}
				MaxLegError = FMath::Max(MaxLegError, FVector::Distance(CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)), TargetTransform.GetLocation()));
			}
			else if (bDriveSweep)
			{
				const double W = FMath::SmoothStep(Sweep::RaiseLeft, Sweep::Launch - 0.02, SweepTime);
				FVector4d Angles = Sweep::LeftArmAngles(SweepTime, FVector4d(Pose.ReturnAngles));
				if (Motion)
					for (int32 Joint = 0; Joint < 4; ++Joint)
						Angles[Joint] = FMath::Clamp(Angles[Joint], CurrentAngles[Joint] - JointStep, CurrentAngles[Joint] + JointStep);
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, Angles);
				const FVector Wrist = Sweep::LeftWristAngles(SweepTime);
				Angle08 = Pose.AnkleOffset = FMath::Lerp(Pose.ReturnAnkleOffset, Wrist.X, W);
				Angle03 = Pose.ShinOffset = FMath::Lerp(Pose.ReturnShinOffset, Wrist.Y, W);
				ApplyFootAngles();
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, FMath::Lerp(Angle01, Wrist.Z, W));
				const FVector Hand = CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex));
				// Preserve the takeoff point of the return step for the final descent onto its IK target.
				if (SweepTime < Sweep::LeftReplant || !Pose.bHasSweepAnchor)
				{
					Pose.SweepAnchorWorld = ExecuteContext.GetToWorldSpaceTransform().TransformPosition(Hand);
					Pose.bHasSweepAnchor = true;
				}
				if (bHasFootControl)
				{
					TargetTransform.SetLocation(Hand);
					Hierarchy->SetGlobalTransformByIndex(FootControlElement, TargetTransform, false, true);
				}
			}
			else if (bHasSteering && !bRecoveryStanding && !bUnfolding && (BarWeight > 0.0 || LiftWeight > 0.0))
			{
				// Rotate inward directly from the planted starting pose; do not re-solve a Cartesian
				// foot path between poses, which can choose a different fold halfway through closure.
				const double Lift = BarWeight < 1.0 ? LiftWeight / (1.0 - BarWeight) : 0.0;
				const double FoldSign = SideIndex == 0 ? -1.0 : 1.0;
				// The released arms swing wide and overfold. The heavier wrist reverses after the elbow.
				const double SwingTime = Lift - (SideIndex == 1 ? 0.035 : 0.0);
				const double ElbowSwing = FMath::SmoothStep(0.0, 0.60, SwingTime) - FMath::SmoothStep(0.60, 0.91, SwingTime);
				const double WristSwing = FMath::SmoothStep(0.42, 0.74, SwingTime) - FMath::SmoothStep(0.74, 0.96, SwingTime);
				FVector4d Raised = Pose.ReturnAngles;
				Raised.Y -= FoldSign * FMath::DegreesToRadians(7.0 * ElbowSwing);
				Raised.W += FoldSign * FMath::DegreesToRadians(14.0 * FMath::SmoothStep(0.0, 0.23, Lift) + 18.0 * ElbowSwing);
				// Share the wrist swing between its two hinges so the first does not dwell on its stop.
				const double RaisedAnkle = Pose.ReturnAnkleOffset
					+ FoldSign * FMath::DegreesToRadians(6.5 * FMath::SmoothStep(0.065, 0.55, Lift) + 5.5 * WristSwing);
				const double RaisedShin = Pose.ReturnShinOffset + FoldSign * FMath::DegreesToRadians(8.5 * WristSwing);
				double WristWeight;
				FVector4d AttackAngles = GetBulldozerClosingHinges(SideIndex, Raised, BarWeight, BulldozerPosePhase, WristWeight);
				const double Pull = BarWeight == 1.0 ? FMath::Clamp(-FrontBarLiftPose, 0.0, 1.0) : 0.0;
				double PullAnkle = 0.0;
				if (Pull > 0.0)
				{
					// Loaded hinge keys fitted to the rigid wrist contact and toe at 17 and 34 cm.
					const FVector4d Mid = SideIndex == 0 ? FVector4d(0.7257, -2.3328, 0.9756, 5.9700) : FVector4d(1.0504, 2.5960, -0.1428, -7.1696);
					const FVector4d End = SideIndex == 0 ? FVector4d(1.5046, -5.1309, 1.8541, 12.5503) : FVector4d(2.2313, 5.8153, -0.2976, -15.1605);
					const double Arc = 4.0 * Pull * (1.0 - Pull);
					AttackAngles += (End * Pull + (Mid - End * 0.5) * Arc) * (UE_DOUBLE_PI / 180.0);
					PullAnkle = FMath::DegreesToRadians(SideIndex == 0 ? -6.6482 * Pull + 0.0823 * Arc : 8.7886 * Pull - 0.1021 * Arc);
				}
				if (Motion)
					for (int32 Index = 0; Index < 4; ++Index)
						AttackAngles[Index] = FMath::Clamp(AttackAngles[Index], CurrentAngles[Index] - JointStep, CurrentAngles[Index] + JointStep);
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, AttackAngles);
				const FVector2D Wrist = GetBulldozerFootAngles(SideIndex);
				const double Ankle = FMath::Lerp(RaisedAnkle, Wrist.X, WristWeight) + PullAnkle;
				const double Shin = FMath::Lerp(RaisedShin, Wrist.Y, WristWeight);
				Pose.AnkleOffset = Motion ? FMath::Clamp(Ankle, Pose.AnkleOffset - JointStep, Pose.AnkleOffset + JointStep) : Ankle;
				Pose.ShinOffset = Motion ? FMath::Clamp(Shin, Pose.ShinOffset - JointStep, Pose.ShinOffset + JointStep) : Shin;
				Angle08 = Pose.AnkleOffset; Angle03 = Pose.ShinOffset;
				Angle05 = Angle04 = 0.0;
				Pose.BulldozerWrist = FVector(Angle08, Angle05, Angle03);
				ApplyFootAngles();
				SetLocalAxisAngle(Hierarchy, Lower01Bone, LocalX, 0.0);
				const FVector ClosingToe = CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex));
				if (BarWeight == 0.0 && Lift < 0.24)
				{
					const FTransform& World = ExecuteContext.GetToWorldSpaceTransform();
					if (Pose.FrontLiftWeight <= 0.0) Pose.ReleaseToeWorld = World.TransformPosition(TargetTransform.GetLocation());
					const FVector PlantedToe = World.InverseTransformPosition(Pose.ReleaseToeWorld);
					// The shoe peels off its last planted point as the elbow gathers.
					const double Rise = FMath::Max(0.0, ClosingToe.Z - PlantedToe.Z);
					constexpr double MaxToeTrail = 7.0;
					const double FreeTrail = MaxToeTrail * FMath::InvSqrt(FMath::Square(MaxToeTrail) + FMath::Square(Rise));
					const double Trail = FMath::Lerp(1.0, FreeTrail, FMath::SmoothStep(0.0, 0.10, Lift))
						* (1.0 - FMath::SmoothStep(0.10, 0.24, Lift));
					const FVector Toe = FMath::Lerp(ClosingToe, PlantedToe, Trail);
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, GetToeTipRest(SideIndex),
						Toe, Iterations, Precision, FVector::UpVector, 0.0, nullptr, Motion, false, INDEX_NONE, true);
				}
				else if (BarWeight > 0.0 && BarWeight < 1.0 && LiftWeight > 0.0 && ClosingToe.Z < Pose.FrontPlantHeight + 12.0)
				{
					// Keep the tucking foot clear of its planted plane without changing its inward bearings.
					FVector Clearance = ClosingToe;
					Clearance.Z = Pose.FrontPlantHeight + 12.0;
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, GetToeTipRest(SideIndex),
						Clearance, Iterations, Precision, FVector::UpVector, 0.0, nullptr, Motion, false, INDEX_NONE, true);
				}
				// Keep the rendered toe offset for a possible interruption during the shoulder stroke.
				const FVector ToeOffset = CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)) - TargetTransform.GetLocation();
				Pose.BulldozerToeOffset = ToeOffset / (BarWeight + LiftWeight);
				MaxLegError = FMath::Max(MaxLegError, ToeOffset.Size());
			}
			else
			{
				const double Bar = SideIndex < 2 ? BarWeight : 0.0;
				const FLegMotionLimits* ContactLimits = bPlantFront ? &MotionLimits : Motion;
				const FVector SupportAxis = Bar > 0.0
					? TargetTransform.GetRotation().RotateVector(FVector(SideIndex == 0 ? 1.0 : -1.0, 0, 0)) : FVector::UpVector;
				const double Fold = (1.0 - Bar) * (FootFolds.IsValidIndex(SideIndex) ? FMath::Clamp(FootFolds[SideIndex], -1.0, 1.0) : 0.0);
				const double RestWeight = 1.0 - FMath::SmoothStep(0.0, 1.0, FMath::Clamp(WakeProgress, 0.0, 1.0));
				const double RecoveryUpright = SideIndex >= 2 && FrontRecoveryProgress >= 0.0 ? FMath::SmoothStep(0.3, 0.6, FrontRecoveryProgress)
					: bRecoveryStanding ? FMath::SmoothStep(0.6, 1.0, FrontRecoveryProgress) : 1.0;
				const double SweepStand = SideIndex == 0 && SweepTime >= Sweep::LeftReplant
					? FMath::SmoothStep(Sweep::LeftReplant, Sweep::LeftPlanted, SweepTime) : 1.0;
				const double Upright = SweepStand * RecoveryUpright * FMath::Lerp((1.0 - RestWeight) * (ShinUprightWeights.IsValidIndex(SideIndex)
					? FMath::Clamp(ShinUprightWeights[SideIndex], 0.0, 1.0)
					: 1.0), 1.0, Bar);
				const double Compression = AnkleCompressions.IsValidIndex(SideIndex)
					? FMath::Clamp(AnkleCompressions[SideIndex], 0.0, 1.0)
					: 0.0;

				// (a) Foot shape. Lower04 folds by the full angle, Lower05/brk_Lower03 by half each,
				// so their alternating bends roughly cancel and the fold changes shape, not shin direction.
				const double StampTime = SweepTime >= 0.0 && SweepTime < Sweep::LastStamp + 0.43 ? Sweep::StampSourceTime(SweepTime) : ComboStompTime;
				const double ArmLoad = SideIndex == 1 && StampTime >= 0.0 ? ComboStomp::RightArmLoad(StampTime) : 0.0;
				const bool bLeftFrontDiagonal = SideIndex == 0 || SideIndex == 3;
				const double SupportFold = FMath::Max(0.0, ComboStomp::SupportLoad(SweepTime < Sweep::LastStamp ? StampTime : -1.0) * (bLeftFrontDiagonal ? 1.0 : -1.0));
				const double PlantReturn = SideIndex < 2 && StompClosure <= -1.0 ? HeavyPlant::Replant(SideIndex, -1.0 - StompClosure) : 0.0;
				const double ReturnToStance = SideIndex == 1 && ComboStompTime >= 0.0
					? FMath::SmoothStep(ComboStomp::HeavyImpact + 1.85, ComboStomp::HeavyImpact + 2.40, ComboStompTime) : PlantReturn;
				const double SweepFold = SweepTime >= 0.0 ? Sweep::HingeFold(SideIndex, SweepTime) : 0.0;
				const double FoldRadians = FMath::DegreesToRadians(FootFoldAngle * Fold + 31.0 * ArmLoad + 16.0 * SupportFold + SweepFold);
				Angle05 += RestBendSign(Hierarchy, Lower08Bone, Lower05Bone, Lower04Bone) * 0.5 * FoldRadians;
				Angle04 += RestBendSign(Hierarchy, Lower05Bone, Lower04Bone, Lower03Bone) * FoldRadians;
				Angle03 += RestBendSign(Hierarchy, Lower04Bone, Lower03Bone, Lower01Bone) * 0.5 * FoldRadians;
				const double Base08 = Angle08
					+ RestBendSign(Hierarchy, Lower00Bone, Lower08Bone, Lower05Bone)
					* FMath::DegreesToRadians(AnkleCompressionAngle) * Compression;
				const double Base03 = Angle03;
				// A hit blends the fitted wrist into the incoming gait or flinch.
				const double ExitWeight = BarWeight + LiftWeight;
				if (bUnfolding) Angle05 = FMath::Lerp(Angle05, Pose.BulldozerWrist.Y, ExitWeight);
				const double MaxShin03 = FMath::DegreesToRadians(MaxShinCorrection);
				const double AnkleCenter = FMath::Clamp(Base08 + Pose.AnkleOffset, Lower08Min, Lower08Max);
				const double AnkleMin = bHasFootPose && Motion ? FMath::Max(Lower08Min, AnkleCenter - JointStep) : Lower08Min;
				const double AnkleMax = bHasFootPose && Motion ? FMath::Min(Lower08Max, AnkleCenter + JointStep) : Lower08Max;
				const double ShinCenter = FMath::Clamp(Pose.ShinOffset, -MaxShin03, MaxShin03);
				const double ShinMin = Base03 + (bHasFootPose && Motion ? FMath::Max(-MaxShin03, ShinCenter - JointStep) : -MaxShin03);
				const double ShinMax = Base03 + (bHasFootPose && Motion ? FMath::Min(MaxShin03, ShinCenter + JointStep) : MaxShin03);
				const FFootContactLimits Limits{Lower08Bone, Lower03Bone,
					FMath::Lerp(AnkleMin, Base08, PlantReturn), FMath::Lerp(AnkleMax, Base08, PlantReturn),
					FMath::Lerp(ShinMin, Base03, PlantReturn), FMath::Lerp(ShinMax, Base03, PlantReturn)};

				const FVector ToeTarget = TargetTransform.GetLocation();
				const FVector ToeRest = GetToeTipRest(SideIndex);
				const FVector RestShinDirection =
					Hierarchy->GetGlobalTransformByIndex(Lower01Bone, true).GetLocation()
					- Hierarchy->GetGlobalTransformByIndex(Lower03Bone, true).GetLocation();
				const FVector ShinRest = FMath::Lerp(RestShinDirection, -SupportAxis * RestShinDirection.Size(), Bar);

				// Upright shin correction: ShinCorrection converges to the full rotation that restores the
				// rest shin direction; Upright scales what is applied. Lower08 takes half of it (within its
				// limit), brk_Lower03 the rest up to MaxShinCorrection; anything left tilts the shin.
				constexpr int32 FootTipPasses = 4;
				constexpr double AnkleUprightShare = 0.5;
				double ShinCorrection = 0.0;
				const int32 PoseBones[] = {UpperBone, bHasSteering ? SteeringBone : UpperBone, MidBone, Lower00Bone, Lower08Bone, Lower05Bone, Lower04Bone, Lower03Bone, Lower01Bone};
				FTransform ContactPose[UE_ARRAY_COUNT(PoseBones)];
				double ContactError = TNumericLimits<double>::Max();
				double ContactMotion = TNumericLimits<double>::Max();
				auto PoseMotion = [&]()
				{
					double Cost = 0.0;
					for (int32 Index = 0; Index < PoweredJointCount; ++Index)
					{
						const FQuat Current = Hierarchy->GetLocalTransformByIndex(PoweredJoints[Index], false).GetRotation();
						Cost += 1.0 - FMath::Min(1.0, FMath::Abs(Current | ReferencePose[Index]));
					}
					Cost += 0.125 * (FMath::Square(ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX) - Base08 - Pose.AnkleOffset)
						+ FMath::Square(ExtractTwistAngle(Hierarchy, Lower03Bone, LocalX) - Base03 - Pose.ShinOffset));
					if (Bar > 0.0)
					{
						const FVector Direction = (Hierarchy->GetGlobalTransformByIndex(Lower08Bone, false).GetLocation()
							- Hierarchy->GetGlobalTransformByIndex(Lower00Bone, false).GetLocation()).GetSafeNormal();
						Cost += 25.0 * Bar * (1.0 + FVector::DotProduct(Direction, SupportAxis));
					}
					return Cost;
				};
				auto PreferPose = [&](const double Error, const double Motion)
				{
					// Sub-tolerance accuracy differences must not buy an entirely different leg pose.
					const double ErrorWindow = Precision * 0.25;
					return Error < ContactError - ErrorWindow || (Error <= ContactError + ErrorWindow && Motion < ContactMotion);
				};
				for (int32 Pass = 0; Pass < FootTipPasses; ++Pass)
				{
					const double Applied = Upright * ShinCorrection;
					Angle08 = FMath::Clamp(Base08 + AnkleUprightShare * Applied, Lower08Min, Lower08Max);
					Angle03 = Base03 + FMath::Clamp(Applied - (Angle08 - Base08), -MaxShin03, MaxShin03);
					if (Pass == 0 && bHasFootPose && Bar <= 0.0)
					{
						Angle08 = FMath::Clamp(Base08 + Pose.AnkleOffset, Lower08Min, Lower08Max);
						Angle03 = Base03 + FMath::Clamp(Pose.ShinOffset, -MaxShin03, MaxShin03);
					}
					if (bUnfolding)
					{
						Angle08 = FMath::Lerp(Angle08, Pose.BulldozerWrist.X, ExitWeight);
						Angle03 = FMath::Lerp(Angle03, Pose.BulldozerWrist.Z, ExitWeight);
					}
					if (ArmLoad > 0.0)
						Angle08 = FMath::Lerp(Angle08, Lower08Max, ArmLoad);
					// Unwind the extraction posture as the foot takes weight again. Otherwise
					// the minimum-motion contact solver can keep the ankle at its loaded stop.
					if (ReturnToStance > 0.0)
					{
						Angle08 = FMath::Lerp(Angle08, Base08, ReturnToStance);
						Angle03 = FMath::Lerp(Angle03, Base03, ReturnToStance);
					}
					Angle08 = FMath::Clamp(Angle08, AnkleMin, AnkleMax);
					Angle03 = FMath::Clamp(Angle03, ShinMin, ShinMax);
					ApplyFootAngles();

					// (b, c) leg solve with the posed foot carried along: the toe tip is the constrained IK effector.
					// Roll through the ankle as the arm straightens, starting from the last planted pose.
					const FFootContactLimits* DriveFoot = bDriveThroughSole && Pass == 0 ? &Limits : nullptr;
					SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, ToeRest, ToeTarget, Iterations, Precision, SupportAxis, Bar, DriveFoot, ContactLimits, true, Bar > 0.0 ? Lower08Bone : INDEX_NONE);
					const double Error = FMath::Max(Precision, FVector::Distance(CurrentRestPoint(Hierarchy, Lower01Bone, ToeRest), ToeTarget));
					const double CandidateMotion = PoseMotion();
					if (PreferPose(Error, CandidateMotion))
					{
						ContactError = Error;
						ContactMotion = CandidateMotion;
						for (int32 Index = 0; Index < UE_ARRAY_COUNT(PoseBones); ++Index)
							ContactPose[Index] = Hierarchy->GetLocalTransformByIndex(PoseBones[Index], false);
					}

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
				// Upright shin presentation cannot spend contact accuracy or bypass the pelvis hinge.
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(PoseBones); ++Index)
					Hierarchy->SetLocalTransformByIndex(PoseBones[Index], ContactPose[Index], false, true);
				if (ContactError > 2.0 * Precision || Bar > 0.0)
				{
					// A tucked foot can make a close target unreachable with a rigid foot shape.
					// Spend the existing ankle/shin range before asking the pelvis to violate its axle.
					// Keep the idle hinge angles as the returning foot finishes taking weight.
					const double Error = SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, ToeRest, ToeTarget,
						Iterations, Precision, SupportAxis, Bar, &Limits, ContactLimits, true, Bar > 0.0 ? Lower08Bone : INDEX_NONE);
					if (!PreferPose(FMath::Max(Precision, Error), PoseMotion()))
					{
						for (int32 Index = 0; Index < UE_ARRAY_COUNT(PoseBones); ++Index)
							Hierarchy->SetLocalTransformByIndex(PoseBones[Index], ContactPose[Index], false, true);
					}
				}
				MaxLegError = FMath::Max(
					MaxLegError,
					FVector::Distance(CurrentRestPoint(Hierarchy, Lower01Bone, ToeRest), ToeTarget));
				Pose.AnkleOffset = ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX) - Base08;
				Pose.ShinOffset = ExtractTwistAngle(Hierarchy, Lower03Bone, LocalX) - Base03;
				if (RearSlidePose < 0.0 && (SideIndex >= 2 || RearSlidePose == BulldozerFourFootPlant) && !bBroken)
				{
					// Keep the same foothold as the chassis drives forward. The toe marker sits
					// above the tread and its height above the floor changes as the shoe rolls.
					const FVector Up = ExecuteContext.GetToWorldSpaceTransform().InverseTransformVectorNoScale(FVector::UpVector);
					const double Floor = FVector::DotProduct(ToeTarget, Up) - ToeRest.Z;
					auto SoleHeight = [&] { return GetBulldozerRearSoleHeight(SideIndex, Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false), Up); };
					const double Support = FMath::Lerp(SoleHeight(), Floor, FMath::Min(1.0, -RearSlidePose));
					const FTransform& World = ExecuteContext.GetToWorldSpaceTransform();
					const bool bDrive = RearSlidePose == -2.0;
					for (int32 Pass = 0; Pass < 3; ++Pass)
					{
						const FVector Toe = CurrentRestPoint(Hierarchy, Lower01Bone, ToeRest);
						FVector Step = ToeTarget - Toe;
						if (Pose.bRearDrivePlant)
						{
							const FTransform Shoe = Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false);
							const FVector Planted = World.InverseTransformPosition(Pose.RearDriveWorld) - Shoe.TransformPosition(Pose.RearDriveLocal);
							Step = FMath::Lerp(Step, Planted, FMath::Clamp(-0.5 * RearSlidePose, 0.0, 1.0));
						}
						const FVector Goal = Toe + FVector::VectorPlaneProject(Step, Up) + Up * (Support - SoleHeight());
						if (Goal.Equals(Toe, Precision)) break;
						// At full compression the shoulder alone cannot free the last few
						// centimetres of tread. Let the forefoot's existing ankle and shin
						// bearings take that load inside their normal travel.
						SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone, ToeRest,
							Goal, Iterations, Precision, Up, 0.0, SideIndex < 2 ? &Limits : nullptr, bRearLiftSupport ? Motion : nullptr, false);
					}
					// As the raised hips pass over the rear shoes, the loaded tread can
					// change edges. Fit that edge directly if the toe solve missed the floor.
					const bool bFitRearTread = SideIndex >= 2 && !bDrive && FMath::Abs(SoleHeight() - Support) > Precision;
					if (bFitRearTread)
					{
						const FTransform Shoe = Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false);
						const FVector Edge = RearTreadSupportLocal(SideIndex, Shoe, Up);
						const FVector AtEdge = Shoe.TransformPosition(Edge);
						const FVector Step = ToeTarget - CurrentRestPoint(Hierarchy, Lower01Bone, ToeRest);
						const FVector Goal = AtEdge + FVector::VectorPlaneProject(Step, Up) + Up * (Support - FVector::DotProduct(AtEdge, Up));
						SolveLegToPoint(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower01Bone,
							Hierarchy->GetGlobalTransformByIndex(Lower01Bone, true).TransformPosition(Edge),
							Goal, Iterations, Precision, Up, 0.0, &Limits, bRearLiftSupport ? Motion : nullptr, false);
					}
					if (SideIndex < 2 || bFitRearTread)
					{
						Pose.AnkleOffset = ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX) - Base08;
						Pose.ShinOffset = ExtractTwistAngle(Hierarchy, Lower03Bone, LocalX) - Base03;
					}
					if (bDrive && !Pose.bRearDrivePlant)
					{
						const FTransform Shoe = Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false);
						Pose.RearDriveLocal = RearTreadSupportLocal(SideIndex, Shoe, Up);
						Pose.RearDriveWorld = World.TransformPosition(Shoe.TransformPosition(Pose.RearDriveLocal));
						Pose.bRearDrivePlant = true;
					}
				}
			}
			if (SideIndex == 0 && bUnfolding && !bRecovery && !bBroken && bTargetsAreFootTips)
			{
				// When a hit interrupts the slide, release the loaded wrist as far as the
				// chassis has risen. Check the actual edges swept by the housing and wrist.
				auto HasClearance = [&]()
				{
					const FTransform Housing = Hierarchy->GetGlobalTransformByIndex(MidBone, false);
					const FTransform Plate = Hierarchy->GetGlobalTransformByIndex(Lower05Bone, false);
					const FTransform Ankle = Hierarchy->GetGlobalTransformByIndex(Lower08Bone, false);
					const double Floor = BulldozerFloorZ + 0.75;
					return Housing.TransformPosition({50.765, -98.192, 46.044}).Z >= Floor
						&& Housing.TransformPosition({50.701, -76.821, 61.598}).Z >= Floor
						&& Plate.TransformPosition({33.575, -62.563, 0.535}).Z >= Floor
						&& Plate.TransformPosition({33.575, -62.036, -2.132}).Z >= Floor
						&& Plate.TransformPosition({41.708, -7.767, 2.121}).Z >= Floor
						&& Plate.TransformPosition({41.708, -7.870, -1.503}).Z >= Floor
						&& Plate.TransformPosition({41.709, -6.003, 5.556}).Z >= Floor
						&& Ankle.TransformPosition({39.751, 4.855, -11.516}).Z >= Floor;
				};
				if (!HasClearance())
				{
					const FVector4d Solved = LegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone);
					double Safe = 0.0, Blocked = 1.0;
					for (int32 Pass = 0; Pass < 5; ++Pass)
					{
						const double Alpha = 0.5 * (Safe + Blocked);
						ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, FMath::Lerp(CurrentAngles, Solved, Alpha));
						if (HasClearance()) Safe = Alpha;
						else Blocked = Alpha;
					}
					ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone, FMath::Lerp(CurrentAngles, Solved, Safe));
				}
			}
			if (SideIndex >= 2 && !bBroken && bTargetsAreFootTips && (bRearSlide || FrontRecoveryProgress >= 0.0))
			{
				// The rear knee carries the sliding load. Roll the actual tread onto the floor
				// as the planted IK hip rotates into its trailing FK axle.
				const FVector Up = ExecuteContext.GetToWorldSpaceTransform().InverseTransformVectorNoScale(FVector::UpVector);
				const bool bCoasting = FrontRecoveryProgress < 0.0 && !Pose.bRearSlideReturning;
				const double Floor = BulldozerFloorZ;
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					const FTransform Shoe = Hierarchy->GetGlobalTransformByIndex(Lower01Bone, false);
					const FVector Tread = Shoe.TransformPosition(RearTreadSupportLocal(SideIndex, Shoe, Up));
					const double Correction = Floor + (bCoasting ? 0.45 * SlideWeight : 0.0) - FVector::DotProduct(Tread, Up);
					if (bCoasting ? FMath::Abs(Correction) < 0.2 : Correction < 0.2) break;
					const FTransform Knee = Hierarchy->GetGlobalTransformByIndex(Lower00Bone, false);
					const FVector Axis = Knee.GetRotation().RotateVector(LocalX);
					const double RisePerRadian = FVector::DotProduct(Up, FVector::CrossProduct(Axis, Tread - Knee.GetLocation()));
					if (FMath::Abs(RisePerRadian) < 1.0) break;
					FTransform Local = Hierarchy->GetLocalTransformByIndex(Lower00Bone, false);
					Local.SetRotation((Local.GetRotation() * FQuat(LocalX, FMath::Clamp(Correction / RisePerRadian, -0.10, 0.10))).GetNormalized());
					Hierarchy->SetLocalTransformByIndex(Lower00Bone, Local, false, true);
				}
				if (SideIndex == 3 && FrontRecoveryProgress >= 0.0 && FrontRecoveryProgress < LeftRelease)
					ClearSupportedRearKnee(Hierarchy, UpperBone, MidBone, Lower00Bone, Lower08Bone, Lower03Bone, Lower01Bone, Up, Floor);
				if (bRearSlide && FrontRecoveryProgress >= 0.0)
				{
					Pose.AnkleOffset = ExtractTwistAngle(Hierarchy, Lower08Bone, LocalX);
					Pose.ShinOffset = ExtractTwistAngle(Hierarchy, Lower03Bone, LocalX);
				}
				if (bCoasting && SlideWeight > UE_SMALL_NUMBER)
				{
					const FVector Toe = CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex));
					Pose.BulldozerToeOffset = (Toe - InputTargets[SideIndex].GetLocation()) / SlideWeight;
				}
				if (bHasFootControl && bUseLocomotorTargets)
				{
					TargetTransform.SetLocation(CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)));
					Hierarchy->SetGlobalTransformByIndex(FootControlElement, TargetTransform, false, true);
				}
			}
			if ((ComboStompTime >= 0.0 || (SweepTime >= 0.0 && SweepTime < Sweep::Launch)) && !bBroken && bUseLocomotorTargets && bTargetsAreFootTips)
				Pose.ComboTipWorld = ExecuteContext.GetToWorldSpaceTransform().TransformPosition(
					CurrentRestPoint(Hierarchy, Lower01Bone, GetToeTipRest(SideIndex)));

			SavePose();
			if (bUseLocomotorTargets && bTargetsAreFootTips && LeapTuck > 0.0)
			{
				// Once airborne the feet are free. Swing each hip around its axle and leave
				// a little give in the knee. Keep the underlying IK pose for the landing blend.
				const bool bFront = SideIndex < 2;
				const double KneeBend = (bLeftLimit ? 1.0 : -1.0) * (bFront ? 53.0 : 72.0);
				// Both rear steering frames are mirrored by the bind pose; negative yaw draws each toe inward.
				const FVector4d Extended(FMath::DegreesToRadians(bFront ? -88.0 : 88.0), FMath::DegreesToRadians(bFront ? 0.0 : -35.0), 0.0,
					FMath::DegreesToRadians(KneeBend));
				const FVector4d Solved = LegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone);
				ApplyLegAngles(Hierarchy, UpperBone, MidBone, Lower00Bone,
					FMath::Lerp(Solved, Extended, LeapTuck));
			}
			// Cache the solver coordinates first; output the roll on the housing so the cylinder
			// stays coaxial. Both pivots lie on the neck axis, so all lower-leg contacts are preserved.
			PresentLegRoll(Hierarchy, UpperBone, MidBone, Lower00Bone);

			const int32 Lower12Bone = LegElement(SideIndex, Lower12);
			double RockerAngle = InputAngle(SideIndex, Lower12);
			if (SideIndex == 3 && !bBroken && FrontRecoveryProgress >= 0.0)
			{
				// Retract the low end of the trailing rocker while the shoe carries the
				// returning chassis. Its axle and the pin driving the cylinder stay fixed.
				RockerAngle += FMath::DegreesToRadians(11.0) * FMath::SmoothStep(0.18, 0.23, FrontRecoveryProgress)
					* (1.0 - FMath::SmoothStep(0.285, 0.33, FrontRecoveryProgress));
			}
			SetLocalAxisAngle(Hierarchy, Lower12Bone, LocalX, RockerAngle);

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
