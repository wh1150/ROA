#include "TerAnimNotify_AttackComboLink.h"
#include "Character/TerMeleeWalkerCharacter.h"

void UTerAnimNotify_AttackComboLink::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	
	if (!IsValid(MeshComp)) return;
	
	ATerMeleeWalkerCharacter* Owner = Cast<ATerMeleeWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Owner) && !Owner->bPlayerDead) Owner->HandleAttackComboLink();
}
