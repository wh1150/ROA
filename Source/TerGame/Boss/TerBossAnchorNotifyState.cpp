#include "Boss/TerBossAnchorNotifyState.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"

void UBossAnchorNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	// 에디터 미리보기 액터처럼 ASC가 없는 대상은 건너뛴다.
	if (UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner()) : nullptr)
	{
		ASC->AddLooseGameplayTag(BossGameplayTags::State_Anchored);
	}
}

void UBossAnchorNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner()) : nullptr)
	{
		if (ASC->HasMatchingGameplayTag(BossGameplayTags::State_Anchored))
		{
			ASC->RemoveLooseGameplayTag(BossGameplayTags::State_Anchored);
		}
	}
}
