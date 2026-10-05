#include "TerAnimNotify_ComboInput.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TerComboComponent.h"

UTerAnimNotify_ComboInput::UTerAnimNotify_ComboInput()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_ComboInput::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->OpenInputBuffer();
	}
}
