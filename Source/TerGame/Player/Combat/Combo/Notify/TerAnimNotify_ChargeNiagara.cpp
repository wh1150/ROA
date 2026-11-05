#include "TerAnimNotify_ChargeNiagara.h"

#include "Components/SkeletalMeshComponent.h"
#include "NiagaraSystem.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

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

UFXSystemComponent* UTerAnimNotify_ChargeNiagara::SpawnEffect(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation)
{
	if (!MeshComp || !Template || Template->IsLooping())
	{
		return nullptr;
	}
	FTransform EffectTransform(RotationOffset, LocationOffset, Scale);
	if (Attached)
	{
		return UTerBulletTimeNiagaraComponent::Spawn(Template, MeshComp->GetOwner(), EffectTransform,
			MeshComp, SocketName, bAbsoluteScale);
	}
	const FTransform SocketTransform = MeshComp->GetSocketTransform(SocketName);
	EffectTransform.SetLocation(SocketTransform.TransformPosition(LocationOffset));
	EffectTransform.SetRotation(SocketTransform.GetRotation() * FQuat(RotationOffset));
	return UTerBulletTimeNiagaraComponent::Spawn(Template, MeshComp->GetOwner(), EffectTransform,
		nullptr, NAME_None, bAbsoluteScale);
}
