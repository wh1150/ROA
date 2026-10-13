#include "Combat/Animation/TerAnimNotifyState_CombatStateWindow.h"

#include "Combat/Component/TerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

void UTerAnimNotifyState_CombatStateWindow::NotifyBegin(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (!MeshComp || !MeshComp->GetOwner())
	{
		return;
	}

	UTerCombatComponent* Combat = MeshComp->GetOwner()->FindComponentByClass<UTerCombatComponent>();
	if (!Combat)
	{
		return;
	}

	if (const FGuid* ExistingHandle = ActiveHandles.Find(MeshComp))
	{
		Combat->RemoveStateWindow(*ExistingHandle);
	}
	const FGuid Handle = Combat->AddStateWindow(GetStateTag());
	if (Handle.IsValid())
	{
		ActiveHandles.Add(MeshComp, Handle);
	}
	else
	{
		ActiveHandles.Remove(MeshComp);
	}
}

void UTerAnimNotifyState_CombatStateWindow::NotifyEnd(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (!MeshComp)
	{
		return;
	}

	FGuid Handle;
	if (ActiveHandles.RemoveAndCopyValue(MeshComp, Handle))
	{
		if (UTerCombatComponent* Combat = MeshComp->GetOwner()
			? MeshComp->GetOwner()->FindComponentByClass<UTerCombatComponent>()
			: nullptr)
		{
			Combat->RemoveStateWindow(Handle);
		}
	}
}

FGameplayTag UTerAnimNotifyState_PerfectGuardWindow::GetStateTag() const
{
	// Keep existing montage references loadable; input now owns the Perfect Guard window.
	return FGameplayTag();
}

FGameplayTag UTerAnimNotifyState_GuardRecovery::GetStateTag() const
{
	return TerCombatGameplayTags::State_GuardRecovery;
}
