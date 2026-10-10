#include "Combat/Animation/TerAnimNotifyState_HyperArmor.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

void UTerAnimNotifyState_HyperArmor::NotifyBegin(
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

	UTerPoiseComponent* Poise = MeshComp->GetOwner()->FindComponentByClass<UTerPoiseComponent>();
	if (!Poise)
	{
		return;
	}

	if (const FTerHyperArmorHandle* ExistingHandle = ActiveHandles.Find(MeshComp))
	{
		Poise->RemoveAttackHyperArmor(*ExistingHandle);
	}
	ActiveHandles.Add(MeshComp, Poise->AddAttackHyperArmor(Multiplier));
}

void UTerAnimNotifyState_HyperArmor::NotifyEnd(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (!MeshComp)
	{
		return;
	}

	if (const FTerHyperArmorHandle* Handle = ActiveHandles.Find(MeshComp))
	{
		if (AActor* Owner = MeshComp->GetOwner())
		{
			if (UTerPoiseComponent* Poise = Owner->FindComponentByClass<UTerPoiseComponent>())
			{
				Poise->RemoveAttackHyperArmor(*Handle);
			}
		}
		ActiveHandles.Remove(MeshComp);
	}
}
