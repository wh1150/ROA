#include "TerAnimNotifyState_AttackMovement.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"

UTerAnimNotifyState_AttackMovement::UTerAnimNotifyState_AttackMovement()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotifyState_AttackMovement::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	UAbilitySystemComponent* AbilitySystem = MeshComp
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	if (UTerGameplayAbility_Attack* Ability = AbilitySystem
		? Cast<UTerGameplayAbility_Attack>(AbilitySystem->GetAnimatingAbility()) : nullptr)
	{
		Ability->BeginAttackMovement(this, TotalDuration);
	}
}

void UTerAnimNotifyState_AttackMovement::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	UAbilitySystemComponent* AbilitySystem = MeshComp
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	if (UTerGameplayAbility_Attack* Ability = AbilitySystem
		? Cast<UTerGameplayAbility_Attack>(AbilitySystem->GetAnimatingAbility()) : nullptr)
	{
		Ability->EndAttackMovement(this);
	}
}
