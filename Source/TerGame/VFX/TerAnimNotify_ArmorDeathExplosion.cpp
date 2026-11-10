#include "VFX/TerAnimNotify_ArmorDeathExplosion.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "VFX/TerArmorVFXComponent.h"

void UTerAnimNotify_ArmorDeathExplosion::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (MeshComp && MeshComp->GetOwner())
		if (auto* VFX = MeshComp->GetOwner()->FindComponentByClass<UTerArmorVFXComponent>()) VFX->TriggerDeathExplosion();
}
