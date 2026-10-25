// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Engine/World.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayEffect.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Fragment/TerItemFragment_BurstModifier.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "System/TerAssetManager.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

bool UTerEquipmentInstance::TryResolveLoadedEquippedAssets(
	const UTerItemDefinition* ItemDefinition,
	FString& OutError,
	TArray<TObjectPtr<UObject>>* OutAssets)
{
	if (OutAssets) OutAssets->Reset();
	OutError.Reset();
	if (!IsValid(ItemDefinition))
	{
		OutError = TEXT("ItemDefinition is invalid.");
		return false;
	}
	if (const auto* Modifier = ItemDefinition->FindFragment<UTerItemFragment_BurstModifier>())
	{
		FTerBurstModifiers Values;
		if (!Modifier->GetModifiers(*ItemDefinition, Values, OutError)) return false;
	}

	TArray<FSoftObjectPath> EquippedPaths;
	const FPrimaryAssetId DefinitionId = ItemDefinition->GetPrimaryAssetId();
	if (!DefinitionId.IsValid()
		|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(EquippedPaths, DefinitionId, { FTerBundles::Equipped }, false))
	{
		OutError = FString::Printf(TEXT("ItemDefinition '%s' with PrimaryAssetId '%s' is not registered."),
			*GetNameSafe(ItemDefinition), *DefinitionId.ToString());
		return false;
	}
	for (const FSoftObjectPath& Path : EquippedPaths)
	{
		UObject* Asset = Path.ResolveObject();
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Equipped asset '%s' is not loaded."), *Path.ToString());
			if (OutAssets) OutAssets->Reset();
			return false;
		}
		if (OutAssets) OutAssets->Add(Asset);
	}
	return true;
}

UTerEquipmentInstance* UTerEquipmentInstance::Create(
	UTerEquipmentManagerComponent* Outer,
	const FTerEquipmentSlot InEquipmentSlot,
	const UTerItemDefinition* InSourceItemDefinition,
	TSubclassOf<ATerPresentationActor> InResolvedPresentationActorClass,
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

	FString ResolveError;
	if (!TryResolveLoadedEquippedAssets(InSourceItemDefinition, ResolveError, &Instance->EquippedAssets))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': %s"), *GetNameSafe(InSourceItemDefinition), *ResolveError);
		return nullptr;
	}
	Instance->EquipmentSlotType = InEquipmentSlot;
	Instance->SourceItemInstance = InSourceItemInstance;
	Instance->SourceItemDefinition = InSourceItemDefinition;
	Instance->ResolvedPresentationActorClass = InResolvedPresentationActorClass;
	return Instance;
}


bool UTerEquipmentInstance::ApplyEffects(UAbilitySystemComponent* ASC, const TArray<FGameplayEffectSpecHandle>& Specs)
{
	FTerEquipmentEffectSource Source;
	FString Error;
	if (const auto* Fragment = SourceItemDefinition->FindFragment<UTerItemFragment_EquipmentEffects>();
		Fragment && !Fragment->GetEffectSource(*SourceItemDefinition, Source, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot resolve equipment effects: %s"), *Error);
		return false;
	}
	EffectRuntime = NewObject<UTerEquipmentEffectRuntime>(this);
	EffectRuntime->Initialize(CastChecked<UTerEquipmentManagerComponent>(GetOuter()), Source, this);
	return EffectRuntime->ApplyEffects(ASC, Specs);
}

void UTerEquipmentInstance::GrantPassiveAbilities(const UTerItemFragment_EquipmentEffects& Effects)
{
	if (EffectRuntime) EffectRuntime->GrantPassiveAbilities();
}

void UTerEquipmentInstance::StartEventSubscriptions(const UTerItemFragment_EquipmentEffects& Effects)
{
	if (EffectRuntime) EffectRuntime->StartEventSubscriptions();
}

void UTerEquipmentInstance::RemoveEquipmentEffects()
{
	if (EffectRuntime) EffectRuntime->RemoveEquipmentEffects();
}
