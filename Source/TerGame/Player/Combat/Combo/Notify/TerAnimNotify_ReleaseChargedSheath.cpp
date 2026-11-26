#include "TerAnimNotify_ReleaseChargedSheath.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "TransformMotion/TerChargedSheathComponent.h"

void UTerAnimNotify_ReleaseChargedSheath::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!MeshComp || !MeshComp->GetOwner()) return;
	if (auto* Presentation = MeshComp->GetOwner()->FindComponentByClass<UTerWeaponPresentationComponent>())
	{
		if (auto* Weapon = Presentation->GetActionPresentedActor())
		{
			if (auto* Sheath = Weapon->FindComponentByClass<UTerChargedSheathComponent>()) Sheath->ReleaseSheath();
		}
	}
}
