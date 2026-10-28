#include "TerAnimNotify_BurstNiagara.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"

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
			Module = Ability->GetActiveBurstSlotUpgradeModule();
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

	UNiagaraComponent* Component = nullptr;
	if (Attached)
	{
		Component = UNiagaraFunctionLibrary::SpawnSystemAttached(System, MeshComp, SocketName,
			LocationOffset, RotationOffset, EAttachLocation::KeepRelativeOffset, true);
	}
	else
	{
		const FTransform SocketTransform = MeshComp->GetSocketTransform(SocketName);
		Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System,
			SocketTransform.TransformPosition(LocationOffset),
			(SocketTransform.GetRotation() * FQuat(RotationOffset)).Rotator(), FVector::OneVector, true);
	}
	if (Component)
	{
		Component->SetUsingAbsoluteScale(bAbsoluteScale);
		Component->SetRelativeScale3D_Direct(Scale);
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->RegisterActorEffect(Component, MeshComp->GetOwner());
		}
	}
	return Component;
}
