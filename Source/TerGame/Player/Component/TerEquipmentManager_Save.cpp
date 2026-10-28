#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveSectionSerialization.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

namespace TerEquipmentManager_SavePrivate
{
	UAbilitySystemComponent* GetAbilitySystem(const AActor* Owner)
	{
		const auto* Interface = Cast<IAbilitySystemInterface>(Owner);
		return Interface ? Interface->GetAbilitySystemComponent() : nullptr;
	}
}

FName UTerEquipmentManagerComponent::GetSaveCategory() const
{
	return FName(TEXT("Items"));
}

FName UTerEquipmentManagerComponent::GetSaveSectionName() const
{
	return FName(TEXT("Equipment"));
}

int32 UTerEquipmentManagerComponent::GetSaveSectionVersion() const
{
	return 2;
}

int32 UTerEquipmentManagerComponent::GetSaveLoadPriority() const
{
	return 200;
}

bool UTerEquipmentManagerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerEquipmentSaveData SaveData;
	SaveData.Entries.Reserve(EquipmentInstances.Num());
	TSet<FGuid> InstanceIds;
	for (const TPair<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		const UTerItemInstance* ItemInstance = Pair.Value ? Pair.Value->GetSourceItemInstance() : nullptr;
		if (!ItemInstance || !ItemInstance->GetInstanceId().IsValid() || !IsValidSlot(Pair.Key) ||
			InstanceIds.Contains(ItemInstance->GetInstanceId()))
		{
			OutError = FString::Printf(TEXT("Committed equipment in slot %s is invalid."), *Pair.Key.ToString());
			return false;
		}
		InstanceIds.Add(ItemInstance->GetInstanceId());
		FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries.AddDefaulted_GetRef();
		SaveEntry.SlotType = Pair.Key.SlotType.ToString();
		SaveEntry.SlotIndex = Pair.Key.SlotIndex;
		SaveEntry.InstanceId = ItemInstance->GetInstanceId().ToString(EGuidFormats::DigitsWithHyphens);
	}
	SaveData.Entries.Sort([](const FTerEquipmentSaveEntry& Left, const FTerEquipmentSaveEntry& Right)
	{
		return Left.SlotType == Right.SlotType ? Left.SlotIndex < Right.SlotIndex : Left.SlotType < Right.SlotType;
	});
	return FTerSaveSectionSerialization::StructToJson(FTerEquipmentSaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerEquipmentManagerComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (!GetCachedSlotLayoutValidity(OutError)) return false;
	if (bResetToDefault) return true;
	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError)) return false;
	if (SaveData.Entries.IsEmpty()) return true;

	const FTerSaveSectionDataView* Inventory = Context.FindSection(TEXT("Items"), TEXT("Inventory"));
	if (!Inventory || Inventory->bResetToDefault || !Inventory->DataJson)
	{
		OutError = TEXT("Equipped items require the saved Inventory section.");
		return false;
	}
	FTerInventorySaveData InventoryData;
	if (!FTerSaveSectionSerialization::JsonToStruct(*Inventory->DataJson, FTerInventorySaveData::StaticStruct(), &InventoryData, OutError)) return false;
	TMap<FGuid, FPrimaryAssetId> DefinitionsByInstance;
	for (const FTerInventorySaveEntry& Entry : InventoryData.Entries)
	{
		FGuid InstanceId;
		if (!FGuid::Parse(Entry.InstanceId, InstanceId) || !InstanceId.IsValid() || DefinitionsByInstance.Contains(InstanceId))
		{
			OutError = TEXT("Saved Inventory contains an invalid or duplicate InstanceId.");
			return false;
		}
		DefinitionsByInstance.Add(InstanceId, FPrimaryAssetId::FromString(Entry.PrimaryAssetId));
	}
	for (const FTerEquipmentSaveEntry& Entry : SaveData.Entries)
	{
		FGameplayTag SlotTag;
		SlotTag.FromExportString(Entry.SlotType);
		if (!IsValidSlot(FTerEquipmentSlot(SlotTag, Entry.SlotIndex))) continue;
		FGuid InstanceId;
		const FPrimaryAssetId* DefinitionId = FGuid::Parse(Entry.InstanceId, InstanceId) ? DefinitionsByInstance.Find(InstanceId) : nullptr;
		if (!DefinitionId || !DefinitionId->IsValid()
			|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(OutRequests.RequiredPaths, *DefinitionId, { FTerBundles::Equipped }, false))
		{
			OutError = FString::Printf(TEXT("Equipped InstanceId '%s' has no registered saved Inventory definition."), *Entry.InstanceId);
			return false;
		}
	}
	return true;
}

bool UTerEquipmentManagerComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	bHasPreparedSaveData = true;
	if (!GetCachedSlotLayoutValidity(OutError)) return false;
	if (bResetToDefault) return true;
	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError)) return false;
	TSet<FString> Slots;
	TSet<FGuid> ItemInstanceIds;
	for (int32 EntryArrayIndex = 0; EntryArrayIndex < SaveData.Entries.Num(); ++EntryArrayIndex)
	{
		const FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries[EntryArrayIndex];
		FGuid InstanceId;
		if (!FGuid::Parse(SaveEntry.InstanceId, InstanceId) || !InstanceId.IsValid() ||
			SaveEntry.SlotIndex < 0 ||
			!SaveEntry.SlotType.StartsWith(TEXT("Ter.Item.Equipment.Slot.")) ||
			ItemInstanceIds.Contains(InstanceId))
		{
			OutError = FString::Printf(TEXT("Entries[%d] has malformed or duplicate slot/InstanceId."), EntryArrayIndex);
			return false;
		}
		FGameplayTag SlotTag;
		SlotTag.FromExportString(SaveEntry.SlotType);
		const FTerEquipmentSlot Slot(SlotTag, SaveEntry.SlotIndex);
		const FString SlotKey = SlotTag.IsValid() ? Slot.ToString() : FString::Printf(TEXT("%s[%d]"), *SaveEntry.SlotType, SaveEntry.SlotIndex);
		if (Slots.Contains(SlotKey))
		{
			OutError = FString::Printf(TEXT("Entries[%d].Slot is duplicated after tag import."), EntryArrayIndex);
			return false;
		}
		if (TerEquipmentSlotCompatibility::IsCommonItemType(SlotTag))
		{
			OutError = TEXT("Common is an item type, not a saved equipment slot.");
			return false;
		}
		Slots.Add(SlotKey);
		ItemInstanceIds.Add(InstanceId);
		if (!IsValidSlot(Slot))
		{
			UE_LOG(LogTer, Warning, TEXT("Skipping saved equipment slot '%s': cell/type is absent from the current layout; item '%s' remains unequipped in Inventory."),
				*SlotKey, *SaveEntry.InstanceId);
			continue;
		}
		FPreparedEquipmentEntry& PreparedEntry = PreparedEquipmentEntries.AddDefaulted_GetRef();
		PreparedEntry.EquipmentSlot = Slot;
		PreparedEntry.ItemInstanceId = InstanceId;
	}
	return true;
}

bool UTerEquipmentManagerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedSaveData)
	{
		OutError = TEXT("Equipment data was not prepared.");
		return false;
	}

	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory)
	{
		OutError = TEXT("The owning InventoryManagerComponent is unavailable.");
		return false;
	}

	for (FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		PreparedEntry.ItemDefinition = Inventory->FindPreparedItemDefinitionByInstanceId(PreparedEntry.ItemInstanceId);
		if (!PreparedEntry.ItemDefinition)
		{
			OutError = FString::Printf(TEXT("ItemInstanceId '%s' is not present in the prepared inventory."), *PreparedEntry.ItemInstanceId.ToString());
			return false;
		}

		if (!ResolveEquippedItemForSaveLoad(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, OutError))
		{
			return false;
		}
	}

	TArray<const UTerItemDefinition*> Definitions;
	for (const auto& Entry : PreparedEquipmentEntries) Definitions.Add(Entry.ItemDefinition);
	return ValidateSetDefinitions(Definitions, OutError);
}

void UTerEquipmentManagerComponent::ApplyPreparedSaveData()
{
	FMutationScope Mutation(*this);
	check(bHasPreparedSaveData);
	ClearSetEffects();
	ResetEquipmentForSaveLoad();

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	check(Inventory);
	for (const FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		UTerItemInstance* ItemInstance = Inventory->FindItemByInstanceId(PreparedEntry.ItemInstanceId);
		check(ItemInstance && ItemInstance->GetDefinition() == PreparedEntry.ItemDefinition);
		// Restore preserves existing MaxPower/duplicate violations; normal requests may not increase them.
		const bool bCommitted = CommitLoadedItemDefinition(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, ItemInstance, false);
		checkf(bCommitted, TEXT("Validated equipment failed to apply for slot %s."), *PreparedEntry.EquipmentSlot.ToString());
	}
}

void UTerEquipmentManagerComponent::DiscardPreparedSaveData()
{
	PreparedEquipmentEntries.Reset();
	bHasPreparedSaveData = false;
}

bool UTerEquipmentManagerComponent::ResolveEquippedItemForSaveLoad(
	const FTerEquipmentSlot EquipmentSlot,
	const UTerItemDefinition* ItemDefinition,
	FString& OutError) const
{
	FTerResolvedEquipmentItem Resolved;
	if (!ResolveLoadedEquipmentItem(EquipmentSlot, ItemDefinition, Resolved, OutError)) return false;
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManager_SavePrivate::GetAbilitySystem(GetOwner());
	if (!AbilitySystem)
	{
		OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("EquipmentEffects.ASC")), TEXT("소유자 ASC가 없음"));
		return false;
	}
	TArray<FGameplayEffectSpecHandle> Specs;
	return !Resolved.bHasEffects || Resolved.EffectSource.BuildEffectSpecs(*AbilitySystem, nullptr, Specs, OutError);
}

void UTerEquipmentManagerComponent::ResetEquipmentForSaveLoad()
{
	FMutationScope Mutation(*this);
	TSet<FTerEquipmentSlot> Slots;
	for (const TPair<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		Slots.Add(Pair.Key);
	}
	for (const TPair<FTerEquipmentSlot, TObjectPtr<const UTerItemDefinition>>& Pair : PendingItemDefinitions)
	{
		Slots.Add(Pair.Key);
	}
	for (const FTerEquipmentSlot EquipmentSlot : Slots)
	{
		ClearEquipmentInternal(EquipmentSlot);
	}
}
