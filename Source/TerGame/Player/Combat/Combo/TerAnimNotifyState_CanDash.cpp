#include "TerAnimNotifyState_CanDash.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TerComboComponent.h"

UTerAnimNotifyState_CanDash::UTerAnimNotifyState_CanDash()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotifyState_CanDash::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->BeginDashWindow(this);
	}
}

void UTerAnimNotifyState_CanDash::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr)
	{
		Combo->EndDashWindow(this);
	}
}
