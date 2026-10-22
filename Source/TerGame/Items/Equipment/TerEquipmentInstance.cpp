// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentInstance.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayEffect.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemDefinition.h"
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

bool UTerEquipmentInstance::ApplyStatEffects(UAbilitySystemComponent* AbilitySystem, const TArray<FGameplayEffectSpecHandle>& Specs)
{
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return false;
	}
	AppliedAbilitySystem = AbilitySystem;
	for (const FGameplayEffectSpecHandle& Spec : Specs)
	{
		const FActiveGameplayEffectHandle Handle = Spec.IsValid()
			? AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()) : FActiveGameplayEffectHandle();
		if (!Handle.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment stat effect for '%s'; rolling back staged effects."), *GetNameSafe(SourceItemDefinition));
			RemoveEquipmentEffects();
			return false;
		}
		AppliedStatEffects.Add(Handle);
	}
	return true;
}

void UTerEquipmentInstance::GrantPassiveAbilities(const UTerItemFragment_EquipmentEffects& Effects)
{
	UAbilitySystemComponent* AbilitySystem = AppliedAbilitySystem.Get();
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return;
	}
	for (const TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>& Ability : Effects.PassiveAbilities)
	{
		GrantedPassiveAbilities.Add(AbilitySystem->GiveAbility(FGameplayAbilitySpec(Ability.Get(), 1, INDEX_NONE, this)));
	}
}

void UTerEquipmentInstance::RemoveEquipmentEffects()
{
	UAbilitySystemComponent* AbilitySystem = AppliedAbilitySystem.Get();
	AppliedAbilitySystem.Reset();
	const TArray<FGameplayAbilitySpecHandle> Abilities = MoveTemp(GrantedPassiveAbilities);
	const TArray<FActiveGameplayEffectHandle> Effects = MoveTemp(AppliedStatEffects);
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return;
	}
	for (const FGameplayAbilitySpecHandle Handle : Abilities)
	{
		AbilitySystem->CancelAbilityHandle(Handle);
		AbilitySystem->ClearAbility(Handle);
	}
	for (const FActiveGameplayEffectHandle Handle : Effects)
	{
		AbilitySystem->RemoveActiveGameplayEffect(Handle);
	}
}
