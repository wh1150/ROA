#include "TerAnimNotify_AttackComboLink.h"
#include "Character/TeMeleerWalkerCharacter.h"

void UTerAnimNotify_AttackComboLink::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	
	if (!IsValid(MeshComp)) return;
	
	ATeMeleerWalkerCharacter* Owner = Cast<ATeMeleerWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Owner) && !Owner->bPlayerDead) Owner->HandleAttackComboLink();
}
