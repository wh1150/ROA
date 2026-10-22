#include "TerAnimNotifyState_CoopFollowPlayer.h"

#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackActor.h"

void UTerAnimNotifyState_CoopFollowPlayer::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	if (ATerCooperativeAttackActor* Attack = MeshComp ? Cast<ATerCooperativeAttackActor>(MeshComp->GetOwner()) : nullptr)
	{
		Attack->BeginFollowPlayer(*this);
	}
}

void UTerAnimNotifyState_CoopFollowPlayer::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (ATerCooperativeAttackActor* Attack = MeshComp ? Cast<ATerCooperativeAttackActor>(MeshComp->GetOwner()) : nullptr)
	{
		Attack->EndFollowPlayer(*this);
	}
}

FString UTerAnimNotifyState_CoopFollowPlayer::GetNotifyName_Implementation() const
{
	return TEXT("Ter Coop Follow Player");
}
