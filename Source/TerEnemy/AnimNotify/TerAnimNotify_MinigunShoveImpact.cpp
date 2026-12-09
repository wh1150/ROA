#include "TerAnimNotify_MinigunShoveImpact.h"

#include "Character/TerMinigunWalkerCharacter.h"

void UTerAnimNotify_MinigunShoveImpact::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!IsValid(MeshComp)) return;

	ATerMinigunWalkerCharacter* Enemy = Cast<ATerMinigunWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Enemy)) Enemy->ShoveImpact();
}
