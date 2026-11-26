#include "TerAnimNotify_SwordAttach.h"

#include "Character/TerMeleeWalkerCharacter.h"

void UTerAnimNotify_SwordAttach::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!IsValid(MeshComp)) return;

	ATerMeleeWalkerCharacter* Walker = Cast<ATerMeleeWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Walker)) Walker->AttachSwordToHand(bAttachToHand);
}

FString UTerAnimNotify_SwordAttach::GetNotifyName_Implementation() const
{
	return bAttachToHand ? TEXT("SwordToHand") : TEXT("SwordToSheath");
}
