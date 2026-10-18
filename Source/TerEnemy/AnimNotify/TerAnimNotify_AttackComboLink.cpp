#include "TerAnimNotify_AttackComboLink.h"
#include "Character/TerWalkerCharacter.h"

void UTerAnimNotify_AttackComboLink::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	
	if (!IsValid(MeshComp)) return;
	
	ATerWalkerCharacter* Owner = Cast<ATerWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Owner) && !Owner->bPlayerDead) Owner->HandleAttackComboLink();
	else UE_LOG(LogTemp, Error, TEXT("TSET"));
}
