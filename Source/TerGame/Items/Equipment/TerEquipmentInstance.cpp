// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Engine/World.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayEffect.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

UTerEquipmentInstance* UTerEquipmentInstance::Create(
	UTerEquipmentManagerComponent* Outer,
	const FTerEquipmentSlot InEquipmentSlot,
	const UTerItemDefinition* InSourceItemDefinition,
	const FTerResolvedEquipmentItem& Resolved,
	UTerItemInstance* InSourceItemInstance)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: EquipmentManagerComponent outer is invalid."));
		return nullptr;
	}

	if (!InEquipmentSlot.IsValid() || !IsValid(InSourceItemInstance) ||
		!IsValid(InSourceItemDefinition) || InSourceItemInstance->GetDefinition() != InSourceItemDefinition)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: slot or source inventory item is invalid."));
		return nullptr;
	}

	UTerEquipmentInstance* Instance = NewObject<UTerEquipmentInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': NewObject failed."), *GetNameSafe(InSourceItemDefinition));
		return nullptr;
	}

	Instance->EquipmentSlotType = InEquipmentSlot;
	Instance->SourceItemInstance = InSourceItemInstance;
	Instance->SourceItemDefinition = InSourceItemDefinition;
	Instance->ResolvedPresentationActorClass = Resolved.PresentationActorClass;
	Instance->EquippedAssets = Resolved.EquippedAssets;
	Instance->AppliedPowerCost = Resolved.PowerCost;
	return Instance;
}


bool UTerEquipmentInstance::ApplyEffects(UAbilitySystemComponent* ASC, const TArray<FGameplayEffectSpecHandle>& Specs,
	const FTerEquipmentEffectSource& Source)
{
	EffectRuntime = NewObject<UTerEquipmentEffectRuntime>(this);
	EffectRuntime->Initialize(CastChecked<UTerEquipmentManagerComponent>(GetOuter()), Source, this);
	return EffectRuntime->ApplyEffects(ASC, Specs);
}

void UTerEquipmentInstance::GrantPassiveAbilities()
{
	if (EffectRuntime) EffectRuntime->GrantPassiveAbilities();
}

const FTerEquipmentEffectSource* UTerEquipmentInstance::GetEffectSource() const
{
	return EffectRuntime ? &EffectRuntime->GetEffectSource() : nullptr;
}

void UTerEquipmentInstance::StartEventSubscriptions()
{
	if (EffectRuntime) EffectRuntime->StartEventSubscriptions();
}

void UTerEquipmentInstance::RemoveEquipmentEffects()
{
	if (EffectRuntime) EffectRuntime->RemoveEquipmentEffects();
}
