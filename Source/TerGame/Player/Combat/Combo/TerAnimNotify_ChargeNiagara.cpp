#include "TerAnimNotify_ChargeNiagara.h"

#include "Components/SkeletalMeshComponent.h"
#include "TerChargeComboComponent.h"

void UTerAnimNotify_ChargeNiagara::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!MeshComp)
	{
		return;
	}
	const UTerChargeComboComponent* ChargeCombo =
		Cast<UTerChargeComboComponent>(UTerComboComponent::FindActiveCombo(MeshComp->GetOwner()));
	if (ChargeCombo && ChargeCombo->IsChargeComplete())
	{
		SpawnedEffect = nullptr;
		return;
	}
	Super::Notify(MeshComp, Animation, EventReference);
}
