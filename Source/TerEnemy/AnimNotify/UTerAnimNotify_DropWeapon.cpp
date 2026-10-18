#include "UTerAnimNotify_DropWeapon.h"

#include "Character/TerWalkerCharacter.h"

void UUTerAnimNotify_DropWeapon::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	
	if (!IsValid(MeshComp)) return;

	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(MeshComp->GetOwner());
	if (IsValid(Enemy)) Enemy->DropWeapon();
}
