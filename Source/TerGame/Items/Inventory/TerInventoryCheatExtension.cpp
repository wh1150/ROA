// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Inventory/TerInventoryCheatExtension.h"

#include "Engine/AssetManager.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/TerItemActionDispatcher.h"
#include "Items/TerItemTags.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInventoryCheatExtension)

#if !UE_BUILD_SHIPPING
namespace TerInventoryCheatExtensionPrivate
{
	bool ParseDebugEquipmentSlot(const TArray<FString>& Args, FGameplayTag ItemSlotType, FTerEquipmentSlot& OutSlot)
	{
		if (Args.Num() < 1 || Args.Num() > 2)
		{
			return false;
		}
		FString IndexText = Args.Num() > 1 ? Args[1] : TEXT("0");
		FGameplayTag SlotType = ItemSlotType;
		FString TypeText;
		FString ExplicitIndex;
		if (IndexText.Split(TEXT("["), &TypeText, &ExplicitIndex))
		{
			if (TypeText.IsEmpty() || !ExplicitIndex.RemoveFromEnd(TEXT("]")))
			{
				return false;
			}
			if (TypeText.Equals(TEXT("Head"), ESearchCase::IgnoreCase) || TypeText.Equals(TEXT("Torso"), ESearchCase::IgnoreCase) ||
				TypeText.Equals(TEXT("Arm"), ESearchCase::IgnoreCase) || TypeText.Equals(TEXT("Leg"), ESearchCase::IgnoreCase))
			{
				TypeText = TEXT("CharacterModule.") + TypeText;
			}
			else if (TypeText.Equals(TEXT("Burst"), ESearchCase::IgnoreCase))
			{
				TypeText = TEXT("BurstModule");
			}
			if (!TypeText.StartsWith(TEXT("Ter.Item.Equipment.Slot.")))
			{
				TypeText = TEXT("Ter.Item.Equipment.Slot.") + TypeText;
			}
			SlotType = FGameplayTag::RequestGameplayTag(FName(*TypeText), false);
			IndexText = MoveTemp(ExplicitIndex);
		}
		if (IndexText.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Character : IndexText)
		{
			if (!FChar::IsDigit(Character))
			{
				return false;
			}
		}
		int32 SlotIndex = INDEX_NONE;
		if (!LexTryParseString(SlotIndex, *IndexText) || SlotIndex < 0 ||
			!TerEquipmentSlotCompatibility::CanEquip(ItemSlotType, SlotType))
		{
			return false;
		}
		OutSlot = FTerEquipmentSlot(SlotType, SlotIndex);
		return true;
	}

	void LogText(const TCHAR* Label, const FText& Text)
	{
		if (Text.IsEmpty())
		{
			UE_LOG(LogTer, Log, TEXT("  %s: <비어 있음>"), Label);
			return;
		}
		TArray<FString> Lines;
		Text.ToString().ParseIntoArrayLines(Lines, false);
		UE_LOG(LogTer, Log, TEXT("  %s: %s"), Label, Lines.IsEmpty() ? TEXT("<비어 있음>") : *Lines[0]);
		for (int32 Index = 1; Index < Lines.Num(); ++Index)
		{
			UE_LOG(LogTer, Log, TEXT("    %s"), *Lines[Index]);
		}
	}
}
#endif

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
	if (!PlayerState || !PlayerState->HasAuthority() || !ItemInstance || !PlayerState->GetAbilitySystemComponent())
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: cannot use index %d; authority, item, or AbilitySystem is unavailable."), InventoryIndex);
		return;
	}

	const int32 TriggeredAbilityCount = TerItemActionDispatcher::SendActionEvent(PlayerState->GetAbilitySystemComponent(), TerItemTags::Action_Use, ItemInstance, PlayerController);
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: use index %d triggered %d ability(s)."), InventoryIndex, TriggeredAbilityCount);
#endif
}

void UTerInventoryCheatExtension::TerInventoryUpgradeChargeIndex(const int32 InventoryIndex)
{
#if !UE_BUILD_SHIPPING
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemInstance* Item = Inventory ? Inventory->FindItemByIndex(InventoryIndex) : nullptr;
	const UTerItemDefinition* Definition = Item ? Item->GetDefinition() : nullptr;
	const UTerItemFragment_Rechargeable* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr;
	const bool bUpgraded = Rechargeable && Rechargeable->Upgrade(Inventory, Item);
	UE_LOG(LogTer, Log, TEXT("INVENTORY CHEAT: upgrade charge item at index %d: %s."), InventoryIndex, bUpgraded ? TEXT("success") : TEXT("rejected"));
#endif
}

void UTerInventoryCheatExtension::TerQuickBarAssign(const int32 SlotIndex, const int32 InventoryIndex)
{
#if !UE_BUILD_SHIPPING
	APlayerController* PlayerController = GetPlayerController();
	ATerPlayerState* PlayerState = PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	UTerQuickBarComponent* QuickBar = PlayerState ? PlayerState->GetQuickBarComponent() : nullptr;
	UTerItemInstance* ItemInstance = Inventory ? Inventory->FindItemByIndex(InventoryIndex) : nullptr;
	const bool bAssigned = QuickBar && QuickBar->AssignItemToSlot(SlotIndex, ItemInstance);
	if (bAssigned)
	{
		UE_LOG(LogTer, Log, TEXT("QUICKBAR CHEAT: assigned inventory index %d to slot %d."), InventoryIndex, SlotIndex);
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("QUICKBAR CHEAT: failed to assign inventory index %d to slot %d."), InventoryIndex, SlotIndex);
	}
#endif
}

void UTerInventoryCheatExtension::TerQuickBarClear(const int32 SlotIndex)
{
#if !UE_BUILD_SHIPPING
	APlayerController* PlayerController = GetPlayerController();
	ATerPlayerState* PlayerState = PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerQuickBarComponent* QuickBar = PlayerState ? PlayerState->GetQuickBarComponent() : nullptr;
	const bool bCleared = QuickBar && QuickBar->ClearSlot(SlotIndex);
	if (bCleared)
	{
		UE_LOG(LogTer, Log, TEXT("QUICKBAR CHEAT: cleared slot %d."), SlotIndex);
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("QUICKBAR CHEAT: failed to clear slot %d."), SlotIndex);
	}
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

void UTerInventoryCheatExtension::TerInventoryInfo(const FString& InventoryIndex)
{
#if !UE_BUILD_SHIPPING
	TCHAR* End = nullptr;
	const int64 ParsedIndex = FCString::Strtoi64(*InventoryIndex, &End, 10);
	if (InventoryIndex.IsEmpty() || End == *InventoryIndex || *End != TEXT('\0') || ParsedIndex < 0 || ParsedIndex > MAX_int32)
	{
		UE_LOG(LogTer, Warning, TEXT("Usage: TerInventoryInfo <InventoryIndex from TerInventoryDump>; expected a nonnegative integer."));
		return;
	}
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemInstance* Item = Inventory ? Inventory->FindItemByIndex(static_cast<int32>(ParsedIndex)) : nullptr;
	const UTerItemDefinition* Definition = Item ? Item->GetDefinition() : nullptr;
	if (!Definition)
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY INFO: index %lld is unavailable. Run TerInventoryDump to find an existing index."), ParsedIndex);
		return;
	}
	// Explicit debug inspection may load selected item passives for their descriptions.
	// Retain them only until this snapshot has been printed; never grant/equip them.
	TArray<TStrongObjectPtr<UClass>> PreviewClasses;
	if (const auto* Effects = Definition->FindFragment<UTerItemFragment_EquipmentEffects>())
	{
		for (const auto& Ability : Effects->PassiveAbilities)
		{
			if (UClass* Class = Ability.LoadSynchronous())
			{
				PreviewClasses.Emplace(Class);
			}
			else
			{
				UE_LOG(LogTer, Warning, TEXT("INVENTORY INFO: passive '%s' could not be loaded; its description is unavailable."), *Ability.ToString());
			}
		}
	}
	UTerItemEntryViewModel* ViewModel = NewObject<UTerItemEntryViewModel>(this);
	ViewModel->Initialize(GetPlayerController(), Item, nullptr, false);
	const FTerItemCommonRow* Common = Definition->GetCommonData();
	UE_LOG(LogTer, Log, TEXT("========== INVENTORY INFO [%lld] %s x%d =========="),
		ParsedIndex, *GetPathNameSafe(Definition), Item->GetStackCount());
	UE_LOG(LogTer, Log, TEXT("[기본 정보] Category=%s, Equipped=%s"),
		*Definition->ItemCategory.ToString(), Item->IsEquipped() ? TEXT("true") : TEXT("false"));
	UE_LOG(LogTer, Log, TEXT("  CommonDataRow: %s / %s"),
		*GetPathNameSafe(Definition->CommonDataRow.DataTable), *Definition->CommonDataRow.RowName.ToString());
	TerInventoryCheatExtensionPrivate::LogText(TEXT("표시 이름 (CommonDataRow.DisplayName)"), ViewModel->DisplayName);
	TerInventoryCheatExtensionPrivate::LogText(TEXT("아이템 설명 (CommonDataRow.Description)"), ViewModel->Description);
	if (Common) TerInventoryCheatExtensionPrivate::LogText(TEXT("도움말 (CommonDataRow.HelpText; InfoText에는 포함하지 않음)"), Common->HelpText);
	UE_LOG(LogTer, Log, TEXT("[InfoText 시작 — ItemEntryViewModel.InfoText 실제 값]"));
	if (ViewModel->InfoText.IsEmpty())
	{
		UE_LOG(LogTer, Log, TEXT("  <추가 정보 없음>"));
	}
	else
	{
		TArray<FString> Lines;
		ViewModel->InfoText.ToString().ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogTer, Log, TEXT("  %s"), *Line);
		}
	}
	UE_LOG(LogTer, Log, TEXT("[InfoText 끝]"));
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
	const FPrimaryAssetId AssetId = ItemPrimaryAssetId.Contains(TEXT(":"))
		? FPrimaryAssetId::FromString(ItemPrimaryAssetId)
		: FPrimaryAssetId(UTerItemDefinition::StaticClass()->GetFName(), FName(*ItemPrimaryAssetId));
	if (!AssetId.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("INVENTORY CHEAT: invalid item selector '%s'. Expected AssetName or Type:AssetName."), *ItemPrimaryAssetId);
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

void UTerInventoryCheatExtension::TerInventoryEquipIndex(const FString& InventoryIndex, const FString& Slot)
{
#if !UE_BUILD_SHIPPING
	const auto* PC = GetPlayerController();
	const auto* PS = PC ? PC->GetPlayerState<ATerPlayerState>() : nullptr;
	auto* Equipment = PS ? PS->GetEquipmentManagerComponent() : nullptr;
	auto* Inventory = GetInventoryManager();
	auto* Item = Inventory && InventoryIndex.IsNumeric() ? Inventory->FindItemByIndex(FCString::Atoi(*InventoryIndex)) : nullptr;
	const auto* Definition = Item ? Item->GetDefinition() : nullptr;
	const auto* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
	TArray<FString> Args { InventoryIndex };
	if (!Slot.IsEmpty()) Args.Add(Slot);
	FTerEquipmentSlot EquipmentSlot;
	if (!Equipment || !Equippable ||
		!TerInventoryCheatExtensionPrivate::ParseDebugEquipmentSlot(Args, Equippable->GetSlotType(*Definition), EquipmentSlot))
	{
		UE_LOG(LogTer, Warning, TEXT("Usage: TerInventoryEquipIndex <InventoryIndex> [SlotIndex|SlotType[SlotIndex]]. Common items require a physical slot, e.g. Head[0] or Burst[0]. CharacterModule.Head[0] and full Ter.Item.Equipment.Slot.* tags are accepted."));
		return;
	}
	const bool bAccepted = Equipment->EquipItem(Item, EquipmentSlot);
	UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: equip index %s %s."), *InventoryIndex, bAccepted ? TEXT("accepted") : TEXT("failed"));
#endif
}

void UTerInventoryCheatExtension::TerInventoryUnequipIndex(const FString& InventoryIndex)
{
#if !UE_BUILD_SHIPPING
	const auto* PC = GetPlayerController();
	const auto* PS = PC ? PC->GetPlayerState<ATerPlayerState>() : nullptr;
	auto* Equipment = PS ? PS->GetEquipmentManagerComponent() : nullptr;
	auto* Inventory = GetInventoryManager();
	auto* Item = Inventory && InventoryIndex.IsNumeric() ? Inventory->FindItemByIndex(FCString::Atoi(*InventoryIndex)) : nullptr;
	// swap-only cells (appearance Head/Torso/Arm/Leg) are not emptied by a plain unequip either
	bool bSwapOnly = false;
	if (Equipment && Item)
	{
		for (const FTerEquipmentSlotLayout& Layout : Equipment->SlotLayout)
		{
			for (int32 Index = 0; Index < Layout.SlotCount && Layout.bSwapOnly; ++Index)
			{
				bSwapOnly |= Equipment->GetEquippedItem(FTerEquipmentSlot(Layout.SlotType, Index)) == Item;
			}
		}
	}
	if (bSwapOnly)
	{
		UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: unequip index %s refused (swap-only slot)."), *InventoryIndex);
		return;
	}
	const bool bSucceeded = Equipment && Item && Equipment->RemoveItemEquipment(Item);
	UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: unequip index %s %s."), *InventoryIndex, bSucceeded ? TEXT("succeeded") : TEXT("failed"));
#endif
}
