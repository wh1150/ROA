#include "TransformMotion/TerBladePoseSampler.h"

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
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

bool FTerBladePoseSampler::Initialize(USkeletalMeshComponent* InAnimationMesh, USceneComponent* WeaponMesh,
	const UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference, const FName BaseSocket,
	const FName TipSocket, const FVector& BaseOffset, const FVector& TipOffset)
{
	Reset();
	const FAnimNotifyEvent* Notify = EventReference.GetNotify();
	if (!InAnimationMesh || !InAnimationMesh->GetSkeletalMeshAsset() || !Animation || !Notify || !WeaponMesh ||
		!WeaponMesh->DoesSocketExist(BaseSocket) || !WeaponMesh->DoesSocketExist(TipSocket))
	{
		return false;
	}
	AnimationMesh = InAnimationMesh;
	SourceAnimation = Animation;
	if (const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>())
	{
		MontageInstanceId = Context->MontageInstanceID;
	}
	StartTime = FMath::Max(0.0f, Notify->GetTriggerTime());
	EndTime = FMath::Min(Animation->GetPlayLength(), Notify->GetEndTriggerTime());
	LastSampleTime = StartTime;
	NextSampleIndex = 1;
	if (EndTime <= StartTime)
	{
		Reset();
		return false;
	}

	// Walk from the weapon up to the character mesh it hangs from, keeping every offset in between.
	const AActor* Owner = InAnimationMesh->GetOwner();
	USceneComponent* Child = WeaponMesh;
	WeaponRelativeTransform = FTransform::Identity;
	while (Child)
	{
		USceneComponent* Parent = Child->GetAttachParent();
		if (!Parent)
		{
			Reset();
			return false;
		}
		if (const USkeletalMeshComponent* ParentMesh = Cast<USkeletalMeshComponent>(Parent);
			ParentMesh && ParentMesh->GetOwner() == Owner)
		{
			break;
		}
		WeaponRelativeTransform = WeaponRelativeTransform * Child->GetRelativeTransform() *
			Parent->GetSocketTransform(Child->GetAttachSocketName(), RTS_Component);
		Child = Parent;
	}
	FTransform AttachmentTransform = Child->GetRelativeTransform();
	if (const UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->GetActionAttachmentTransform(Child, AttachmentTransform);
	}
	WeaponRelativeTransform = WeaponRelativeTransform * AttachmentTransform;

	// Sampled bones and their socket offsets must use the same source skeleton.
	const FName SocketName = Child->GetAttachSocketName();
	const USkeletalMeshSocket* Socket = InAnimationMesh->GetSocketByName(SocketName);
	const int32 BoneIndex = InAnimationMesh->GetBoneIndex(Socket ? Socket->BoneName : SocketName);
	if (BoneIndex == INDEX_NONE)
	{
		Reset();
		return false;
	}
	AttachSocketTransform = Socket ? Socket->GetSocketLocalTransform() : FTransform::Identity;
	const FReferenceSkeleton& Skeleton = InAnimationMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FBoneIndexType> RequiredBones;
	for (int32 Index = BoneIndex; Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
	{
		RequiredBones.Insert(static_cast<FBoneIndexType>(Index), 0);
	}
	PoseBones.InitializeTo(RequiredBones, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll),
		*InAnimationMesh->GetSkeletalMeshAsset());
	AttachBoneIndex = PoseBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BoneIndex));
	LocalBase = WeaponMesh->GetSocketTransform(BaseSocket, RTS_Component).TransformPosition(BaseOffset);
	LocalTip = WeaponMesh->GetSocketTransform(TipSocket, RTS_Component).TransformPosition(TipOffset);
	bInitialized = true;
	return true;
}

void FTerBladePoseSampler::Reset()
{
	AnimationMesh.Reset();
	SourceAnimation.Reset();
	PoseBones.Reset();
	AttachBoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
	AttachSocketTransform = FTransform::Identity;
	WeaponRelativeTransform = FTransform::Identity;
	LocalBase = LocalTip = FVector::ZeroVector;
	StartTime = EndTime = LastSampleTime = 0.0f;
	NextSampleIndex = 1;
	MontageInstanceId = INDEX_NONE;
	bLastSampleWasEnd = false;
	bInitialized = false;
}

bool FTerBladePoseSampler::Evaluate(const float AnimationTime, FVector& OutBase, FVector& OutTip,
	const FTransform* ComponentTransform) const
{
	const USkeletalMeshComponent* Mesh = AnimationMesh.Get();
	const UAnimSequenceBase* Animation = SourceAnimation.Get();
	if (!bInitialized || !Mesh || !Animation || !PoseBones.IsValid() ||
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
		// Follows one source animation, without AnimBP slot blending.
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
	FTransform BoneTransform = Pose[AttachBoneIndex];
	for (FCompactPoseBoneIndex Parent = PoseBones.GetParentBoneIndex(AttachBoneIndex); Parent.IsValid();
		Parent = PoseBones.GetParentBoneIndex(Parent))
	{
		BoneTransform = BoneTransform * Pose[Parent];
	}
	const FTransform& MeshTransform = ComponentTransform ? *ComponentTransform : Mesh->GetComponentTransform();
	const FTransform WeaponTransform = WeaponRelativeTransform * AttachSocketTransform * BoneTransform * MeshTransform;
	OutBase = WeaponTransform.TransformPosition(LocalBase);
	OutTip = WeaponTransform.TransformPosition(LocalTip);
	return !OutBase.ContainsNaN() && !OutTip.ContainsNaN();
}

bool FTerBladePoseSampler::GetAnimationTime(const FAnimNotifyEventReference& EventReference, float& OutAnimationTime) const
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

ETerBladeSampleResult FTerBladePoseSampler::SampleUntil(const float AnimationTime, const bool bIncludeEnd,
	const float Interval, FOnSample OnSample, const FTransform* PreviousComponentTransform)
{
	const USkeletalMeshComponent* Mesh = AnimationMesh.Get();
	if (!bInitialized || !Mesh || !FMath::IsFinite(Interval) || Interval <= UE_KINDA_SMALL_NUMBER)
	{
		return ETerBladeSampleResult::Failed;
	}
	const float TargetTime = FMath::Clamp(AnimationTime, StartTime, EndTime);
	if (TargetTime < LastSampleTime - UE_KINDA_SMALL_NUMBER)
	{
		// A loop, backward section jump or editor scrub must not connect across a discontinuity.
		return ETerBladeSampleResult::Discontinuous;
	}
	const float RangeStart = LastSampleTime;
	const float RangeLength = TargetTime - RangeStart;
	const FTransform CurrentComponentTransform = Mesh->GetComponentTransform();
	FTransform BlendedTransform;
	const auto PlaceAt = [&](const float Time) -> const FTransform*
	{
		if (!PreviousComponentTransform)
		{
			return nullptr;
		}
		const float Alpha = RangeLength > UE_KINDA_SMALL_NUMBER ? FMath::Clamp((Time - RangeStart) / RangeLength, 0.0f, 1.0f) : 1.0f;
		BlendedTransform.Blend(*PreviousComponentTransform, CurrentComponentTransform, Alpha);
		return &BlendedTransform;
	};

	float NextTime = StartTime + NextSampleIndex * Interval;
	while (NextTime <= TargetTime)
	{
		// A grid sample right after an explicitly requested end sample would only add a degenerate segment.
		if (bLastSampleWasEnd && NextTime <= LastSampleTime + Interval * 0.25f)
		{
			++NextSampleIndex;
			NextTime = StartTime + NextSampleIndex * Interval;
			continue;
		}
		FVector Base, Tip;
		if (!Evaluate(NextTime, Base, Tip, PlaceAt(NextTime)))
		{
			return ETerBladeSampleResult::Failed;
		}
		LastSampleTime = NextTime;
		++NextSampleIndex;
		bLastSampleWasEnd = false;
		if (!OnSample(Base, Tip, NextTime))
		{
			return ETerBladeSampleResult::Stopped;
		}
		NextTime = StartTime + NextSampleIndex * Interval;
	}
	if (bIncludeEnd && TargetTime > LastSampleTime)
	{
		FVector Base, Tip;
		if (!Evaluate(TargetTime, Base, Tip, PlaceAt(TargetTime)))
		{
			return ETerBladeSampleResult::Failed;
		}
		LastSampleTime = TargetTime;
		bLastSampleWasEnd = true;
		if (!OnSample(Base, Tip, TargetTime))
		{
			return ETerBladeSampleResult::Stopped;
		}
	}
	return ETerBladeSampleResult::Completed;
}
