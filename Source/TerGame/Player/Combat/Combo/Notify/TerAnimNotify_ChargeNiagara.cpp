#include "TerAnimNotify_ChargeNiagara.h"

#include "Components/SkeletalMeshComponent.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"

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
	if (UWorld* World = MeshComp->GetWorld())
	{
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->RegisterActorEffect(Cast<UNiagaraComponent>(GetSpawnedEffect()), MeshComp->GetOwner());
		}
	}
}
