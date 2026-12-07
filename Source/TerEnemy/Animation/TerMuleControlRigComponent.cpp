#include "Animation/TerMuleControlRigComponent.h"

#include "Animation/RigUnits/TerRigUnit_MuleBulldozer.h"
#include "Character/TerMuleCarrier.h"
#include "ControlRig.h"
#include "ControlRigAnimInstance.h"

void UTerMuleControlRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	using namespace Ter::MuleRig;
	ATerMuleCarrier* Carrier = Cast<ATerMuleCarrier>(GetOwner());
	const bool bWindup = Carrier && Carrier->SlamPhase == ETerMuleSlamPhase::BulldozerWindup;
	const bool bRebound = Carrier && Carrier->RigBulldozerPose.Z >= -3.0 && Carrier->RigBulldozerPose.Z <= -2.0;
	const bool bImpact = Carrier && LastSample != INDEX_NONE && Carrier->SlamPhase == ETerMuleSlamPhase::BulldozerHold;
	const bool bSample = bWindup || bRebound || bImpact;
	if (!bSample && LastSample == INDEX_NONE && CancelBlend <= 0.0f)
	{
		Super::TickComponent(DeltaTime, TickType, TickFunction);
		return;
	}

	UControlRigAnimInstance* Animation = Carrier ? Cast<UControlRigAnimInstance>(Carrier->GetMesh()->GetAnimInstance()) : nullptr;
	URigHierarchy* Hierarchy = GetControlRig() ? GetControlRig()->GetHierarchy() : nullptr;
	if (!Animation || !Hierarchy || !bUpdateRigOnTick)
	{
		LastSample = INDEX_NONE;
		CancelBlend = 0.0f;
		Super::TickComponent(DeltaTime, TickType, TickFunction);
		return;
	}
	auto CaptureBones = [&](FRigPose& Pose)
	{
		if (Pose.Num() == 0 || uint32(Pose.HierarchyTopologyVersion) != Hierarchy->GetTopologyVersion())
			Pose = Hierarchy->GetPose(false, ERigElementType::Bone, TArrayView<const FRigElementKey>());
		else
			for (FRigPoseElement& Bone : Pose)
				Bone.LocalTransform = Hierarchy->GetLocalTransformByIndex(Bone.Index.GetIndex(), false);
	};
	auto SetBones = [&](const FRigPose& Pose, float Weight = 1.0f)
	{
		Hierarchy->SetPose(Pose, ERigTransformType::CurrentLocal, ERigElementType::Bone, TArrayView<const FRigElementKey>(), Weight);
	};
	if (bSample)
	{
		constexpr double Hz = 60.0;
		const double Windup = FMath::Max(Carrier->BulldozerWindupTime, 0.05f);
		const double End = Windup + BulldozerAuthoredReboundSeconds;
		const double Progress = bWindup ? 0.0 : bImpact ? 1.0 : -2.0 - Carrier->RigBulldozerPose.Z;
		const double Time = bWindup ? FMath::Clamp(double(Carrier->SlamElapsed), 0.0, Windup)
			: Windup + Progress * BulldozerAuthoredReboundSeconds;
		const int32 UpperFrame = FMath::CeilToInt(Time * Hz - 1.e-6);
		const FVector LiveLocation = GetComponentLocation();
		const FVector Direction = Carrier->BulldozerDirection;
		const FTransform LiveReference = bWindup ? GetBulldozerPreparationBody(Time / Windup)
			: Carrier->GetBulldozerSurfaceBody(Carrier->RigBulldozerPose);
		const FTransform BodyOffset = Carrier->BodyPresentation.GetRelativeTransform(LiveReference);
		const double RiseSeconds = FMath::Max(Carrier->BulldozerPushTime, 0.05f);
		const double Release = GetBulldozerPlaybackProgress(Carrier->BulldozerFootReleaseDelay, RiseSeconds,
			FMath::Max(Carrier->BulldozerGatherTime, 0.05f) + FMath::Max(Carrier->BulldozerStrikeTime, 0.05f));
		if (LastSample == INDEX_NONE || UpperFrame < LastSample)
		{
			LastSample = INDEX_NONE;
			CaptureBones(NextPose);
			PreviousPose = NextPose;
			CancelBlend = 0.0f;
		}
		else if (LastSample < UpperFrame)
			SetBones(NextPose);

		// The gait and IK retain the previous solution. Supply the torso, targets and
		// rig origin at each source frame; the gameplay capsule and hit events stay on game time.
		while (LastSample < UpperFrame)
		{
			const double SampleTime = FMath::Min(++LastSample / Hz, End);
			const double P = FMath::Clamp((SampleTime - Windup) / BulldozerAuthoredReboundSeconds, 0.0, 1.0);
			const bool bPreparing = SampleTime <= Windup;
			const FVector Pose = bPreparing ? FVector(0, 0, BulldozerWindupPose)
				: SampleTime >= End ? GetBulldozerImpactPose(0.0) : GetBulldozerReboundPose(P, Release, RiseSeconds);
			const FTransform Body = bPreparing ? GetBulldozerPreparationBody(SampleTime / Windup) : Carrier->GetBulldozerSurfaceBody(Pose);
			TGuardValue<FVector> SamplePose(Carrier->RigBulldozerPose, Pose);
			TGuardValue<FTransform> SampleBody(Carrier->BodyPresentation, BodyOffset * Body);
			SetWorldLocation(LiveLocation + Direction * (GetBulldozerSlamTravel(P) - GetBulldozerSlamTravel(Progress)));
			Super::TickComponent(static_cast<float>(1.0 / Hz), TickType, TickFunction);
			if (LastSample >= UpperFrame - 1)
			{
				Swap(PreviousPose, NextPose);
				CaptureBones(NextPose);
			}
		}
		SetWorldLocation(LiveLocation);
		const double LowerTime = (LastSample - 1) / Hz;
		const double UpperTime = FMath::Min(LastSample / Hz, End);
		const double Weight = FMath::Clamp((Time - LowerTime) / (UpperTime - LowerTime), 0.0, 1.0);
		SetBones(PreviousPose);
		SetBones(NextPose, Weight);
		static const FName PoseVariable(TEXT("CarrierBulldozerPose"));
		static const FName BodyVariable(TEXT("CarrierBodyPresentation"));
		GetControlRig()->SetPublicVariableValue<FVector>(PoseVariable, Carrier->RigBulldozerPose);
		GetControlRig()->SetPublicVariableValue<FTransform>(BodyVariable, Carrier->BodyPresentation);
		if (bImpact) LastSample = INDEX_NONE;
	}
	else
	{
		// Interrupt from the pose the player saw between the two source samples.
		if (LastSample != INDEX_NONE)
		{
			CaptureBones(PreviousPose);
			LastSample = INDEX_NONE;
			CancelBlend = 1.0f;
		}
		Super::TickComponent(DeltaTime, TickType, TickFunction);
		SetBones(PreviousPose, CancelBlend);
		CancelBlend = FMath::Max(0.0f, CancelBlend - DeltaTime / 0.08f);
	}

	// MapRig maps the whole skeleton in rig space. Publish only the displayed
	// interpolation to the mesh; the next IK step resumes from NextPose.
	auto& Output = Animation->GetControlRigProxyOnGameThread()->StoredTransforms;
	const FTransform RigToMesh = GetComponentTransform().GetRelativeTransform(Carrier->GetMesh()->GetComponentTransform());
	for (const FControlRigComponentMappedElement& Map : MappedElements)
		if (Map.SceneComponent == Carrier->GetMesh() && Map.ElementType == ERigElementType::Bone && Map.ElementIndex != INDEX_NONE && Map.SubIndex != INDEX_NONE)
			Output.FindOrAdd(FMeshPoseBoneIndex(Map.SubIndex)) = Hierarchy->GetGlobalTransformByIndex(Map.ElementIndex, false) * RigToMesh;
}
