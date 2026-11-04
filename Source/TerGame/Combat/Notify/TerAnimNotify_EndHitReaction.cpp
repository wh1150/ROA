#include "Combat/Notify/TerAnimNotify_EndHitReaction.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

UTerAnimNotify_EndHitReaction::UTerAnimNotify_EndHitReaction()
{
	bIsNativeBranchingPoint = true;
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

void UTerAnimNotify_EndHitReaction::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	UTerPlayerCombatComponent* Combat = Owner ? Owner->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	if (Combat && Context)
	{
		Combat->EndHitReaction(Context->MontageInstanceID);
	}
}

void UTerAnimNotify_EndHitReaction::BranchingPointNotify(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	Notify(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}
