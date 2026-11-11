#include "Boss/Animation/TerAnimNode_FootLock.h"

#include "Animation/AnimInstanceProxy.h"
#include "TwoBoneIK.h"

void FTerAnimNode_FootLock::UpdateInternal(const FAnimationUpdateContext& Context)
{
	Super::UpdateInternal(Context);
	DeltaTime = Context.GetDeltaTime();
}

void FTerAnimNode_FootLock::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FTerFootLockLeg& Leg : Legs)
	{
		Leg.ThighBone.Initialize(RequiredBones);
		Leg.CalfBone.Initialize(RequiredBones);
		Leg.FootBone.Initialize(RequiredBones);
	}
}

bool FTerAnimNode_FootLock::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if (Legs.IsEmpty()) { return false; }
	for (const FTerFootLockLeg& Leg : Legs)
	{
		if (!Leg.ThighBone.IsValidToEvaluate(RequiredBones) || !Leg.CalfBone.IsValidToEvaluate(RequiredBones)
			|| !Leg.FootBone.IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
	}
	return true;
}

void FTerAnimNode_FootLock::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FTransform& ToWorld = Output.AnimInstanceProxy->GetComponentTransform();
	const FBoneContainer& BoneContainer = Output.Pose.GetPose().GetBoneContainer();
	States.SetNum(Legs.Num());

	const bool bTeleported = bHasLastComponentLocation
		&& FVector::DistSquared(ToWorld.GetLocation(), LastComponentLocation) > FMath::Square(TeleportDistance);
	LastComponentLocation = ToWorld.GetLocation();
	bHasLastComponentLocation = true;
	const float ReleaseStep = ReleaseBlendTime > UE_KINDA_SMALL_NUMBER ? DeltaTime / ReleaseBlendTime : 1.0f;

	for (int32 Index = 0; Index < Legs.Num(); ++Index)
	{
		const FTerFootLockLeg& Leg = Legs[Index];
		FLegState& State = States[Index];
		if (bTeleported) { State = FLegState(); }

		const FCompactPoseBoneIndex ThighIndex = Leg.ThighBone.GetCompactPoseIndex(BoneContainer);
		const FCompactPoseBoneIndex CalfIndex = Leg.CalfBone.GetCompactPoseIndex(BoneContainer);
		const FCompactPoseBoneIndex FootIndex = Leg.FootBone.GetCompactPoseIndex(BoneContainer);
		FTransform Thigh = Output.Pose.GetComponentSpaceTransform(ThighIndex);
		FTransform Calf = Output.Pose.GetComponentSpaceTransform(CalfIndex);
		FTransform Foot = Output.Pose.GetComponentSpaceTransform(FootIndex);
		const FVector KneeTarget = Calf.GetLocation();

		// 아직 되돌리는 중이면 실제 발 위치는 애니메이션 위치 + 남은 오프셋이다.
		const float ReleaseWeight = 1.0f - FMath::SmoothStep(0.0f, 1.0f, State.ReleaseAlpha);
		FTransform Target = Foot;
		Target.AddToTranslation(State.ReleaseOffset * ReleaseWeight);
		Target.SetRotation(FQuat::Slerp(FQuat::Identity, State.ReleaseRotation, ReleaseWeight) * Foot.GetRotation());

		bool bLock = Output.Curve.Get(Leg.LockCurveName) >= 0.5f;
		if (bLock)
		{
			if (!State.bLocked)
			{
				State.LockedWorld = Target * ToWorld;
				State.bLocked = true;
			}
			const FTransform Locked = State.LockedWorld.GetRelativeTransform(ToWorld);
			bLock = FVector::DistSquared(Locked.GetLocation(), Foot.GetLocation()) <= FMath::Square(MaxLockDistance);
			if (bLock) { Target = Locked; }
		}
		if (!bLock)
		{
			if (State.bLocked)
			{
				const FTransform Locked = State.LockedWorld.GetRelativeTransform(ToWorld);
				State.ReleaseOffset = Locked.GetLocation() - Foot.GetLocation();
				State.ReleaseRotation = Locked.GetRotation() * Foot.GetRotation().Inverse();
				State.ReleaseAlpha = 0.0f;
				State.bLocked = false;
				Target = Locked;
			}
			State.ReleaseAlpha = FMath::Min(1.0f, State.ReleaseAlpha + ReleaseStep);
		}

		if (Target.Equals(Foot, UE_KINDA_SMALL_NUMBER)) { continue; }
		AnimationCore::SolveTwoBoneIK(Thigh, Calf, Foot, KneeTarget, Target.GetLocation(), false, 1.0, 1.0);
		Foot.SetRotation(Target.GetRotation());
		OutBoneTransforms.Add(FBoneTransform(ThighIndex, Thigh));
		OutBoneTransforms.Add(FBoneTransform(CalfIndex, Calf));
		OutBoneTransforms.Add(FBoneTransform(FootIndex, Foot));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}
