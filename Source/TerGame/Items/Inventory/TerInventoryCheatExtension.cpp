// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Inventory/TerInventoryCheatExtension.h"

#include "AbilitySystemComponent.h"
#include "Engine/AssetManager.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInventoryCheatExtension)

void UTerInventoryCheatExtension::TerInventoryAdd(const FString& ItemPrimaryAssetId, const int32 Quantity)
{
#if !UE_BUILD_SHIPPING
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemDefinition* Definition = LoadItemDefinition(ItemPrimaryAssetId);
	if (!Inventory || !Definition)
	{
		return;
	}
	const int32 Added = Inventory->AddItemDefinition(Definition, Quantity);
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: added %d/%d of %s; total=%d."),
		Added, Quantity, *ItemPrimaryAssetId, Inventory->GetQuantityByDefinition(Definition));
#endif
}

void UTerInventoryCheatExtension::TerInventoryRemove(const FString& ItemPrimaryAssetId, const int32 Quantity)
{
#if !UE_BUILD_SHIPPING
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemDefinition* Definition = LoadItemDefinition(ItemPrimaryAssetId);
	if (!Inventory || !Definition)
	{
		return;
	}
	const int32 Removed = Inventory->RemoveItemDefinition(Definition, Quantity);
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: removed %d/%d of %s; total=%d."),
		Removed, Quantity, *ItemPrimaryAssetId, Inventory->GetQuantityByDefinition(Definition));
#endif
}

void UTerInventoryCheatExtension::TerInventoryRemoveIndex(const int32 InventoryIndex, const int32 Quantity)
{
#if !UE_BUILD_SHIPPING
	if (UTerInventoryManagerComponent* Inventory = GetInventoryManager())
	{
		const int32 Removed = Inventory->RemoveItemByIndex(InventoryIndex, Quantity);
		UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: removed %d/%d from index %d."), Removed, Quantity, InventoryIndex);
	}
#endif
}

void UTerInventoryCheatExtension::TerInventoryUseIndex(const int32 InventoryIndex)
{
#if !UE_BUILD_SHIPPING
	APlayerController* PlayerController = GetPlayerController();
	ATerPlayerState* PlayerState = PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	UTerItemInstance* ItemInstance = Inventory ? Inventory->FindItemByIndex(InventoryIndex) : nullptr;
	UAbilitySystemComponent* AbilitySystem = PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr;
	if (!PlayerState || !PlayerState->HasAuthority() || !ItemInstance || !AbilitySystem)
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: cannot use index %d; authority, item, or AbilitySystem is unavailable."), InventoryIndex);
		return;
	}

	FGameplayEventData Payload;
	Payload.EventTag = TerItemTags::Event_Use;
	Payload.Instigator = PlayerController;
	Payload.Target = PlayerState;
	Payload.OptionalObject = ItemInstance;
	const int32 TriggeredAbilityCount = AbilitySystem->HandleGameplayEvent(TerItemTags::Event_Use, &Payload);
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: use index %d triggered %d ability(s)."), InventoryIndex, TriggeredAbilityCount);
#endif
}

void UTerInventoryCheatExtension::TerInventoryDump()
{
#if !UE_BUILD_SHIPPING
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	if (!Inventory)
	{
		return;
	}

	const TArray<FTerInventoryEntry> Entries = Inventory->GetInventoryEntries();
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: %d stack(s)."), Entries.Num());
	for (const FTerInventoryEntry& Entry : Entries)
	{
		const UTerItemInstance* Instance = Entry.GetItemInstance();
		const UTerItemDefinition* Definition = Instance ? Instance->GetDefinition() : nullptr;
		UE_LOG(LogTer, Log, TEXT("  [%d] %s x%d InstanceId=%s Equipped=%s"),
			Entry.GetInventoryIndex(),
			*GetNameSafe(Definition),
			Instance ? Instance->GetStackCount() : 0,
			Instance ? *Instance->GetInstanceId().ToString() : TEXT("Invalid"),
			Instance && Instance->IsEquipped() ? TEXT("true") : TEXT("false"));
	}
#endif
}

UTerInventoryManagerComponent* UTerInventoryCheatExtension::GetInventoryManager() const
{
	const APlayerController* PlayerController = GetPlayerController();
	const ATerPlayerState* PlayerState = PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	if (!PlayerState)
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: TerPlayerState is unavailable."));
		return nullptr;
	}
	return PlayerState->GetInventoryManagerComponent();
}

UTerItemDefinition* UTerInventoryCheatExtension::LoadItemDefinition(const FString& ItemPrimaryAssetId) const
{
	const FPrimaryAssetId AssetId = FPrimaryAssetId::FromString(ItemPrimaryAssetId);
	if (!AssetId.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: invalid PrimaryAssetId '%s'. Expected TerItemDefinition:AssetName."), *ItemPrimaryAssetId);
		return nullptr;
	}

	const FSoftObjectPath AssetPath = UAssetManager::Get().GetPrimaryAssetPath(AssetId);
	UTerItemDefinition* Definition = Cast<UTerItemDefinition>(AssetPath.TryLoad());
	if (!Definition)
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: ItemDefinition '%s' is not registered or could not be loaded."), *ItemPrimaryAssetId);
	}
	return Definition;
}
