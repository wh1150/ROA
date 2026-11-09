#include "TerAnimNotify_RifleWalkerFire.h"

void UTerAnimNotify_RifleWalkerFire::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	// 기존 몽타주와의 호환을 유지한다. 격발과 발사음은 공격 어빌리티에서 처리한다.
}
