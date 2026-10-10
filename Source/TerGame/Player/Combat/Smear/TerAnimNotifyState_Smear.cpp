#include "Player/Combat/Smear/TerAnimNotifyState_Smear.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/Data/TerSmearEffectPreset.h"
#include "Player/Data/TerSmearTargetPreset.h"

void UTerAnimNotifyState_Smear::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	// The weapon uses its own AttackSmearEffectPreset; EffectPreset/TargetPreset drive the character body smear.
	if (Presentation)
	{
		Presentation->StartNotifySmear(MeshComp, EventReference);
	}
	if (TargetPreset && EffectPreset)
	{
		Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	}
}

void UTerAnimNotifyState_Smear::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	if (Presentation)
	{
		Presentation->EndNotifySmear(MeshComp, EventReference);
	}
	if (TargetPreset && EffectPreset)
	{
		Super::NotifyEnd(MeshComp, Animation, EventReference);
	}
}

FString UTerAnimNotifyState_Smear::GetNotifyName_Implementation() const
{
	return EffectPreset ? FString::Printf(TEXT("Smear: %s"), *EffectPreset->GetName()) : Super::GetNotifyName_Implementation();
}

TArray<UActorComponent*> UTerAnimNotifyState_Smear::GetSmearComponents(USkeletalMeshComponent* MeshComp) const
{
	TArray<UActorComponent*> Components;
	const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!Owner || !SmearComponentClass || !TargetPreset)
	{
		return Components;
	}

	UActorComponent* ClassComponent = Owner->FindComponentByClass(SmearComponentClass);
	if (TargetPreset->DynamicSmearsComponentTags.IsEmpty())
	{
		if (ClassComponent)
		{
			Components.Add(ClassComponent);
		}
		return Components;
	}

	for (const FName& Tag : TargetPreset->DynamicSmearsComponentTags)
	{
		const TArray<UActorComponent*> TaggedComponents = Owner->GetComponentsByTag(SmearComponentClass, Tag);
		UActorComponent* Component = TaggedComponents.IsEmpty() ? ClassComponent : TaggedComponents[0];
		if (Component)
		{
			Components.AddUnique(Component);
		}
	}
	return Components;
}
