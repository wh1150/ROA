#include "TerAnimNotify_CanMove.h"

#include "Combat/Component/TerCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Combo/TerComboComponent.h"

UTerAnimNotify_CanMove::UTerAnimNotify_CanMove()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotify_CanMove::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	// FindActiveCombo returns the combo component even when idle, so only an attack in progress takes this notify.
	UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Owner);
	if (Combo && Combo->IsAttacking())
	{
		Combo->EnterCanMove();
	}
	else if (UTerCombatComponent* Combat = Owner ? Owner->FindComponentByClass<UTerCombatComponent>() : nullptr)
	{
		// Outside an attack the notify ends a guard reaction early (for example the heavy guard end section).
		Combat->EnterGuardReactionCanMove();
	}
}
