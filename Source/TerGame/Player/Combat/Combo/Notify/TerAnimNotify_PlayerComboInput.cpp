#include "TerAnimNotify_PlayerComboInput.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Combo/TerComboComponent.h"

UTerAnimNotify_PlayerComboInput::UTerAnimNotify_PlayerComboInput()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_PlayerComboInput::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Owner))
	{
		Combo->OpenInputBuffer();
	}
}
