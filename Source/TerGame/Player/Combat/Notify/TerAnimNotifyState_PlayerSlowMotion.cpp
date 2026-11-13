#include "Player/Combat/Notify/TerAnimNotifyState_PlayerSlowMotion.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

UTerAnimNotifyState_PlayerSlowMotion::UTerAnimNotifyState_PlayerSlowMotion()
{
	bIsNativeBranchingPoint = true;
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

int32 UTerAnimNotifyState_PlayerSlowMotion::FindActiveRequest(USkeletalMeshComponent* MeshComp,
	const FAnimNotifyEventReference& EventReference) const
{
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 InstanceId = Context ? Context->MontageInstanceID : INDEX_NONE;
	return ActiveRequests.IndexOfByPredicate([MeshComp, InstanceId](const FActiveSlowMotion& Request)
	{
		return Request.Mesh == MeshComp && Request.MontageInstanceId == InstanceId;
	});
}

void UTerAnimNotifyState_PlayerSlowMotion::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	if (!World || !World->IsGameWorld() || !Cast<ATerCharacter>(MeshComp->GetOwner())
		|| !Event || !FMath::IsFinite(Event->GetDuration()) || Event->GetDuration() <= UE_SMALL_NUMBER)
	{
		return;
	}
	NotifyEnd(MeshComp, Animation, EventReference);
	ActiveRequests.RemoveAll([](const FActiveSlowMotion& Request) { return !Request.Mesh.IsValid(); });
	UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>();
	if (!TimeControl)
	{
		return;
	}
	const FGuid Handle = TimeControl->RequestAnimationSlowMotion(*SlowMotionCurve.GetRichCurveConst(), MeshComp, Priority);
	if (Handle.IsValid())
	{
		const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		FActiveSlowMotion& Request = ActiveRequests.AddDefaulted_GetRef();
		Request.Mesh = MeshComp;
		Request.MontageInstanceId = Context ? Context->MontageInstanceID : INDEX_NONE;
		Request.Handle = Handle;
		NotifyTick(MeshComp, Animation, 0.0f, EventReference);
	}
}

void UTerAnimNotifyState_PlayerSlowMotion::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	const int32 Index = FindActiveRequest(MeshComp, EventReference);
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	if (Index == INDEX_NONE || !Event || Event->GetDuration() <= UE_SMALL_NUMBER)
	{
		return;
	}
	float AnimationTime = EventReference.GetCurrentAnimationTime();
	const FActiveSlowMotion& Request = ActiveRequests[Index];
	if (Request.MontageInstanceId != INDEX_NONE)
	{
		UAnimInstance* AnimInstance = MeshComp->GetAnimInstance();
		const FAnimMontageInstance* Instance = AnimInstance
			? AnimInstance->GetMontageInstanceForID(Request.MontageInstanceId) : nullptr;
		if (!Instance || Instance->IsStopped() || !Instance->Montage)
		{
			NotifyEnd(MeshComp, Animation, EventReference);
			return;
		}
		AnimationTime = Instance->GetPosition();
		if (Animation != Instance->Montage)
		{
			if (Instance->Montage->SlotAnimTracks.Num() != 1)
			{
				NotifyEnd(MeshComp, Animation, EventReference);
				return;
			}
			const FAnimSegment* Segment = Instance->Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(AnimationTime);
			if (!Segment || Segment->GetAnimReference() != Animation)
			{
				NotifyEnd(MeshComp, Animation, EventReference);
				return;
			}
			AnimationTime = Segment->ConvertTrackPosToAnimPos(AnimationTime);
		}
	}
	if (UTerTimeControlSubsystem* TimeControl = MeshComp->GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		const float Progress = (AnimationTime - Event->GetTriggerTime()) / Event->GetDuration();
		TimeControl->UpdateSlowMotionProgress(Request.Handle, Progress);
	}
}

void UTerAnimNotifyState_PlayerSlowMotion::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!MeshComp || !MeshComp->GetWorld())
	{
		return;
	}
	const int32 Index = FindActiveRequest(MeshComp, EventReference);
	if (Index == INDEX_NONE)
	{
		return;
	}
	if (UTerTimeControlSubsystem* TimeControl = MeshComp->GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		TimeControl->CancelSlowMotion(ActiveRequests[Index].Handle);
	}
	ActiveRequests.RemoveAtSwap(Index, 1, EAllowShrinking::No);
}

void UTerAnimNotifyState_PlayerSlowMotion::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyBegin(Payload.SkelMeshComponent, Payload.SequenceAsset,
		Payload.NotifyEvent ? Payload.NotifyEvent->GetDuration() : 0.0f, Reference);
}

void UTerAnimNotifyState_PlayerSlowMotion::BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyTick(Payload.SkelMeshComponent, Payload.SequenceAsset, FrameDeltaTime, Reference);
}

void UTerAnimNotifyState_PlayerSlowMotion::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyEnd(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}
