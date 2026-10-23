// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"

#include "AbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameplayAbilitySpec.h"
#include "Templates/UnrealTemplate.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemActionTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_EquipmentPassive)

bool UTerGameplayAbility_EquipmentPassive::ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const { return true; }
void UTerGameplayAbility_EquipmentPassive::GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<FTerItemInfoRow>& OutRows) const {}
void UTerGameplayAbility_EquipmentPassive::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const {}

bool UTerGameplayAbility_EquipmentPassive::ResolveSourceKeys(const UObject* Source, FName& OutItemRowName, FGameplayTag& OutSetTag)
{
	OutItemRowName = NAME_None;
	OutSetTag = FGameplayTag();
	if (const auto* Equipment = Cast<UTerEquipmentInstance>(Source))
	{
		if (const auto* Definition = Equipment->GetSourceItemDefinition()) OutItemRowName = Definition->GetRowName();
	}
	else if (const auto* Runtime = Cast<UTerEquipmentEffectRuntime>(Source))
	{
		Runtime->GetSourceKeys(OutItemRowName, OutSetTag);
	}
	return !OutItemRowName.IsNone() != OutSetTag.IsValid();
}

UTerGameplayAbility_EquipmentPassive::UTerGameplayAbility_EquipmentPassive()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(TerCombatGameplayTags::Ability_EquipmentPassive);
	SetAssetTags(Tags);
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
