#include "TerAnimNotify_BurstNiagara.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraSystem.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

UFXSystemComponent* UTerAnimNotify_BurstNiagara::SpawnEffect(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation)
{
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}

	const UTerBurstSlotUpgradeModuleData* Module = nullptr;
	if (World->IsGameWorld())
	{
		const UAbilitySystemComponent* AbilitySystem =
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner());
		const UTerGameplayAbility_Attack* Ability = AbilitySystem
			? Cast<UTerGameplayAbility_Attack>(AbilitySystem->GetAnimatingAbility()) : nullptr;
		if (Ability && Ability->IsActive())
		{
			for (const UTerBurstSlotUpgradeModuleData* Candidate : Ability->GetActiveBurstSlotUpgradeModules())
			{
				const TObjectPtr<UNiagaraSystem>* Override = Candidate ? Candidate->NiagaraOverrides.Find(Template) : nullptr;
				if (Override && *Override)
				{
					Module = Candidate;
					break;
				}
			}
		}
	}
#if WITH_EDITORONLY_DATA
	else if (World->WorldType == EWorldType::EditorPreview)
	{
		Module = PreviewModule;
	}
#endif

	UNiagaraSystem* System = Template;
	if (Module)
	{
		const TObjectPtr<UNiagaraSystem>* Override = Module->NiagaraOverrides.Find(Template);
		if (Override && *Override)
		{
			System = Override->Get();
		}
	}
	if (!System || System->IsLooping())
	{
		return nullptr;
	}

	FTransform EffectTransform(RotationOffset, LocationOffset, Scale);
	if (Attached)
	{
		return UTerBulletTimeNiagaraComponent::Spawn(System, MeshComp->GetOwner(), EffectTransform,
			MeshComp, SocketName, bAbsoluteScale);
	}
	const FTransform SocketTransform = MeshComp->GetSocketTransform(SocketName);
	EffectTransform.SetLocation(SocketTransform.TransformPosition(LocationOffset));
	EffectTransform.SetRotation(SocketTransform.GetRotation() * FQuat(RotationOffset));
	return UTerBulletTimeNiagaraComponent::Spawn(System, MeshComp->GetOwner(), EffectTransform,
		nullptr, NAME_None, bAbsoluteScale);
}
