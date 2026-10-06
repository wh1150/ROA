#include "TerAnimNotify_CanMove.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TerComboComponent.h"

UTerAnimNotify_CanMove::UTerAnimNotify_CanMove()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_CanMove::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->EnterCanMove();
	}
}
