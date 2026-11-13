#include "TerAnimNotify_PlayerComboTransition.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Combo/TerComboComponent.h"

UTerAnimNotify_PlayerComboTransition::UTerAnimNotify_PlayerComboTransition()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_PlayerComboTransition::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Owner))
	{
		Combo->OpenTransition();
	}
}
