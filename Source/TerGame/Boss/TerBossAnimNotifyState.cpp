#include "Boss/TerBossAnimNotifyState.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"

namespace BossAnimNotifyStatePrivate
{
	void SendWindowEvent(USkeletalMeshComponent* MeshComp, FGameplayTag Tag)
	{
		// 에디터 미리보기 액터처럼 ASC가 없는 대상에는 보내지 않는다.
		if (MeshComp && Tag.IsValid() && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner()))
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
	BossAnimNotifyStatePrivate::SendWindowEvent(MeshComp, BeginEventTag);
}

void UBossAnimNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	BossAnimNotifyStatePrivate::SendWindowEvent(MeshComp, EndEventTag);
}
