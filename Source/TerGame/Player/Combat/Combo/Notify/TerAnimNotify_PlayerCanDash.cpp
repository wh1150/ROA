#include "TerAnimNotify_PlayerCanDash.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Combo/TerComboComponent.h"

UTerAnimNotify_PlayerCanDash::UTerAnimNotify_PlayerCanDash()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_PlayerCanDash::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Owner))
	{
		Combo->OpenDash();
	}
}
