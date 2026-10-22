// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "Templates/UnrealTemplate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_EquipmentPassive)

UTerGameplayAbility_EquipmentPassive::UTerGameplayAbility_EquipmentPassive()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void UTerGameplayAbility_EquipmentPassive::OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	{
		TGuardValue<bool> GrantGuard(bHandlingAbilityGrant, true);
		Super::OnGiveAbility(ActorInfo, Spec);
	}
	TryActivatePassive(ActorInfo, Spec);
}

void UTerGameplayAbility_EquipmentPassive::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnAvatarSet(ActorInfo, Spec);
	if (!bHandlingAbilityGrant)
	{
		TryActivatePassive(ActorInfo, Spec);
	}
}

void UTerGameplayAbility_EquipmentPassive::TryActivatePassive(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) const
{
	if (!ActorInfo || !ActorInfo->IsNetAuthority() || !ActorInfo->AvatarActor.IsValid() || Spec.IsActive() || Spec.PendingRemove)
	{
		return;
	}
	if (UAbilitySystemComponent* AbilitySystem = ActorInfo->AbilitySystemComponent.Get())
	{
		AbilitySystem->TryActivateAbility(Spec.Handle, false);
	}
}
