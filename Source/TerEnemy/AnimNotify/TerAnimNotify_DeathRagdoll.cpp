#include "TerAnimNotify_DeathRagdoll.h"
#include "Character/TerWalkerCharacter.h"

void UTerAnimNotify_DeathRagdoll::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	
	if (!IsValid(MeshComp)) return;

	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Enemy)) Enemy->EnableDeathRagdoll();
}
