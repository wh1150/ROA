#include "Boss/BossAnimNotifyState.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	void SendWindowEvent(USkeletalMeshComponent* MeshComp, FGameplayTag Tag)
	{
		if (MeshComp && MeshComp->GetOwner() && Tag.IsValid())
		{
			FGameplayEventData Data;
			Data.EventTag = Tag;
			Data.Instigator = MeshComp->GetOwner();
			UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(MeshComp->GetOwner(), Tag, Data);
		}
	}
}

void UBossAnimNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	SendWindowEvent(MeshComp, BeginEventTag);
}

void UBossAnimNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	SendWindowEvent(MeshComp, EndEventTag);
}
