#include "TerAnimNotify_ComboTransition.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TerComboComponent.h"

UTerAnimNotify_ComboTransition::UTerAnimNotify_ComboTransition()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_ComboTransition::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->OpenTransition();
	}
}
