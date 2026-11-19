#include "TerAnimNotifyState_PlayerAttackSpeed.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"

void UTerAnimNotifyState_PlayerAttackSpeed::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	UAbilitySystemComponent* AbilitySystem = MeshComp
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	if (UTerGameplayAbility_Attack* Ability = AbilitySystem
		? Cast<UTerGameplayAbility_Attack>(AbilitySystem->GetAnimatingAbility()) : nullptr)
	{
		Ability->BeginAttackSpeed(this);
	}
}

void UTerAnimNotifyState_PlayerAttackSpeed::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	UAbilitySystemComponent* AbilitySystem = MeshComp
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	if (UTerGameplayAbility_Attack* Ability = AbilitySystem
		? Cast<UTerGameplayAbility_Attack>(AbilitySystem->GetAnimatingAbility()) : nullptr)
	{
		Ability->EndAttackSpeed(this);
	}
}
