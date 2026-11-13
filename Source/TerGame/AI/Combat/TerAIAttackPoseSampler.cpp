#include "AI/Combat/TerAIAttackPoseSampler.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyQueue.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"

bool FTerAIAttackPoseSampler::Initialize(USkeletalMeshComponent* InAnimationMesh, USceneComponent* TraceMesh,
	const UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference,
	TConstArrayView<FName> SocketNames)
{
	Reset();
	const FAnimNotifyEvent* Notify = EventReference.GetNotify();
	if (!InAnimationMesh || !InAnimationMesh->GetSkeletalMeshAsset() || !TraceMesh || !Animation ||
		!Notify || SocketNames.IsEmpty())
	{
		return false;
	}
	StartTime = FMath::Max(0.0f, Notify->GetTriggerTime());
	EndTime = FMath::Min(Animation->GetPlayLength(), Notify->GetEndTriggerTime());
	if (EndTime <= StartTime)
	{
		return false;
	}
	AnimationMesh = InAnimationMesh;
	SourceAnimation = Animation;
	NotifyInstanceId = EventReference.GetNotifyInstanceID();
	if (const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>())
	{
		MontageInstanceId = Context->MontageInstanceID;
	}

	// A separate weapon follows its attachment bone; body sockets each follow their own bone.
	FTransform AttachmentTransform = FTransform::Identity;
	FName AttachmentSocket;
	if (TraceMesh != InAnimationMesh)
	{
		USceneComponent* Child = TraceMesh;
		while (Child->GetAttachParent() != InAnimationMesh)
		{
			USceneComponent* Parent = Child->GetAttachParent();
			if (!Parent)
			{
				Reset();
				return false;
			}
			AttachmentTransform = AttachmentTransform * Child->GetRelativeTransform() *
				Parent->GetSocketTransform(Child->GetAttachSocketName(), RTS_Component);
			Child = Parent;
		}
		AttachmentTransform = AttachmentTransform * Child->GetRelativeTransform();
		AttachmentSocket = Child->GetAttachSocketName();
	}

	TArray<FBoneIndexType> RequiredBones;
	TArray<int32, TInlineAllocator<32>> BoneIndices;
	const FReferenceSkeleton& Skeleton = InAnimationMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	for (FName SocketName : SocketNames)
	{
		if (!TraceMesh->DoesSocketExist(SocketName))
		{
			Reset();
			return false;
		}
		const FName SourceSocket = TraceMesh == InAnimationMesh ? SocketName : AttachmentSocket;
		const USkeletalMeshSocket* Socket = InAnimationMesh->GetSocketByName(SourceSocket);
		const int32 BoneIndex = InAnimationMesh->GetBoneIndex(Socket ? Socket->BoneName : SourceSocket);
		if (BoneIndex == INDEX_NONE)
		{
			Reset();
			return false;
		}
		FSocketBinding& Binding = SocketBindings.AddDefaulted_GetRef();
		Binding.LocalTransform = Socket ? Socket->GetSocketLocalTransform() : FTransform::Identity;
		if (TraceMesh != InAnimationMesh)
		{
			Binding.LocalTransform = TraceMesh->GetSocketTransform(SocketName, RTS_Component) *
				AttachmentTransform * Binding.LocalTransform;
		}
		BoneIndices.Add(BoneIndex);
		for (int32 Index = BoneIndex; Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
		{
			RequiredBones.AddUnique(static_cast<FBoneIndexType>(Index));
		}
	}
	RequiredBones.Sort();
	PoseBones.InitializeTo(RequiredBones, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll),
		*InAnimationMesh->GetSkeletalMeshAsset());
	for (int32 Index = 0; Index < SocketBindings.Num(); ++Index)
	{
		SocketBindings[Index].BoneIndex = PoseBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BoneIndices[Index]));
	}
	SocketTransforms.SetNum(SocketBindings.Num());
	if (!Evaluate(StartTime, InAnimationMesh->GetComponentTransform()))
	{
		Reset();
		return false;
	}
	return true;
}

void FTerAIAttackPoseSampler::Reset()
{
	AnimationMesh.Reset();
	SourceAnimation.Reset();
	PoseBones.Reset();
	SocketBindings.Reset();
	SocketTransforms.Reset();
	StartTime = EndTime = 0.0f;
	NotifyInstanceId = MontageInstanceId = INDEX_NONE;
}

bool FTerAIAttackPoseSampler::MatchesNotify(const FAnimNotifyEventReference& EventReference) const
{
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	return IsInitialized() && NotifyInstanceId == EventReference.GetNotifyInstanceID() &&
		MontageInstanceId == (Context ? Context->MontageInstanceID : INDEX_NONE);
}

bool FTerAIAttackPoseSampler::GetAnimationTime(const FAnimNotifyEventReference& EventReference, float& OutAnimationTime) const
{
	OutAnimationTime = EventReference.GetCurrentAnimationTime();
	if (MontageInstanceId != INDEX_NONE)
	{
		const USkeletalMeshComponent* Mesh = AnimationMesh.Get();
		UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
		const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(MontageInstanceId) : nullptr;
		if (!Instance || Instance->IsStopped() || !Instance->Montage)
		{
			return false;
		}
		OutAnimationTime = Instance->GetPosition();
		if (SourceAnimation.Get() != Instance->Montage)
		{
			if (Instance->Montage->SlotAnimTracks.Num() != 1)
			{
				return false;
			}
			const FAnimSegment* Segment = Instance->Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(OutAnimationTime);
			if (!Segment || Segment->GetAnimReference() != SourceAnimation.Get())
			{
				return false;
			}
			OutAnimationTime = Segment->ConvertTrackPosToAnimPos(OutAnimationTime);
		}
	}
	return FMath::IsFinite(OutAnimationTime);
}

bool FTerAIAttackPoseSampler::Evaluate(float AnimationTime, const FTransform& MeshTransform)
{
	const USkeletalMeshComponent* Mesh = AnimationMesh.Get();
	const UAnimSequenceBase* Animation = SourceAnimation.Get();
	if (!IsInitialized() || !Mesh || !Animation || !PoseBones.IsValid() || MeshTransform.ContainsNaN() ||
		Mesh->GetSkeletalMeshAsset() != PoseBones.GetSkeletalMeshAsset())
	{
		return false;
	}
	FMemMark Mark(FMemStack::Get());
	FCompactPose Pose;
	Pose.SetBoneContainer(&PoseBones);
	FBlendedCurve Curve;
	Curve.InitFrom(PoseBones);
	UE::Anim::FStackAttributeContainer Attributes;
	FAnimationPoseData PoseData(Pose, Curve, Attributes);
	const FAnimExtractContext ExtractContext(AnimationTime, true);
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].AnimTrack.IsAdditive() ||
			!Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(AnimationTime))
		{
			return false;
		}
		Montage->SlotAnimTracks[0].AnimTrack.GetAnimationPose(PoseData, ExtractContext);
	}
	else
	{
		if (Animation->IsValidAdditive())
		{
			return false;
		}
		Animation->GetAnimationPose(PoseData, ExtractContext);
	}
	FCSPose<FCompactPose> ComponentPose;
	ComponentPose.InitPose(MoveTemp(Pose));
	for (int32 Index = 0; Index < SocketBindings.Num(); ++Index)
	{
		const FSocketBinding& Binding = SocketBindings[Index];
		SocketTransforms[Index] = Binding.LocalTransform * ComponentPose.GetComponentSpaceTransform(Binding.BoneIndex) * MeshTransform;
		if (SocketTransforms[Index].ContainsNaN())
		{
			return false;
		}
	}
	return true;
}
