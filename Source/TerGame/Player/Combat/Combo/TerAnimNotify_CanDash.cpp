#include "TerAnimNotify_CanDash.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TerComboComponent.h"

UTerAnimNotify_CanDash::UTerAnimNotify_CanDash()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_CanDash::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->OpenDash();
	}
}
