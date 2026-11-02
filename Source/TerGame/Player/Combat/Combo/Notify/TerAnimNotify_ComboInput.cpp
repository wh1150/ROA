#include "TerAnimNotify_ComboInput.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Combo/TerComboComponent.h"

UTerAnimNotify_ComboInput::UTerAnimNotify_ComboInput()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_ComboInput::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Owner))
	{
		Combo->OpenInputBuffer();
	}
}
