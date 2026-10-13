#include "Boss/TerBossAnimNotify.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"

void UBossAnimNotify::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	// 에디터 미리보기 액터처럼 ASC가 없는 대상에는 보내지 않는다.
	if (MeshComp && EventTag.IsValid() && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner()))
	{
		FGameplayEventData EventData;
		EventData.EventTag = EventTag;
		EventData.Instigator = MeshComp->GetOwner();
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(MeshComp->GetOwner(), EventTag, EventData);
	}
}
