// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerInventoryManagerComponent.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"
#include "Items/Fragment/TerItemFragment_Pickup.h"
#include "Items/World/TerItemPickupActor.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInventoryManagerComponent)

namespace TerInventoryManagerComponentPrivate
{
	const UTerItemDefinition* FindLoadedItemDefinition(const FPrimaryAssetId& ItemId)
	{
		if (!ItemId.IsValid())
		{
			return nullptr;
		}

		const FSoftObjectPath AssetPath = UTerAssetManager::Get().GetPrimaryAssetPath(ItemId);
		const UTerItemDefinition* Definition = AssetPath.IsValid() ? Cast<UTerItemDefinition>(AssetPath.ResolveObject()) : nullptr;
		return Definition && Definition->GetPrimaryAssetId() == ItemId ? Definition : nullptr;
	}
}

int32 UTerInventoryManagerComponent::AddItemDefinition(const UTerItemDefinition* ItemDefinition, const int32 Quantity)
{
	if (!CanMutateInventory() || !IsValid(ItemDefinition) || Quantity <= 0)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot add inventory item '%s': authority, definition, or quantity is invalid."), *GetNameSafe(ItemDefinition));
		return 0;
	}

	const int32 MaxStackCount = ItemDefinition->GetMaxStackCount();
	if (MaxStackCount <= 0)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot add inventory item '%s': MaxStackCount must be positive."), *GetNameSafe(ItemDefinition));
		return 0;
	}

	int32 ExistingCapacity = 0;
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		if (Entry.ItemInstance && Entry.ItemInstance->GetDefinition() == ItemDefinition)
		{
			ExistingCapacity += MaxStackCount - Entry.ItemInstance->GetStackCount();
		}
	}

	const int32 NewItemQuantity = FMath::Max(Quantity - ExistingCapacity, 0);
	const int32 NewStackCount = FMath::DivideAndRoundUp(NewItemQuantity, MaxStackCount);
	if (NewStackCount > 0 && NextInventoryIndex > MAX_int32 - NewStackCount)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot add inventory item '%s': inventory index space is exhausted."), *GetNameSafe(ItemDefinition));
		return 0;
	}

	TArray<TObjectPtr<UTerItemInstance>> NewInstances;
	NewInstances.Reserve(NewStackCount);
	int32 RemainingNewQuantity = NewItemQuantity;
	while (RemainingNewQuantity > 0)
	{
		const int32 StackQuantity = FMath::Min(RemainingNewQuantity, MaxStackCount);
		UTerItemInstance* NewInstance = UTerItemInstance::Create(this, ItemDefinition, StackQuantity);
		if (!NewInstance)
		{
			return 0;
		}
		NewInstances.Add(NewInstance);
		RemainingNewQuantity -= StackQuantity;
	}

	int32 RemainingQuantity = Quantity;
	for (FTerInventoryEntry& Entry : InventoryEntries)
	{
		UTerItemInstance* Instance = Entry.ItemInstance;
		if (!Instance || Instance->GetDefinition() != ItemDefinition || Instance->GetStackCount() >= MaxStackCount)
		{
			continue;
		}

		const int32 AddedToStack = FMath::Min(RemainingQuantity, MaxStackCount - Instance->GetStackCount());
		Instance->SetStackCount(Instance->GetStackCount() + AddedToStack);
		RemainingQuantity -= AddedToStack;
		BroadcastChange(ETerInventoryChangeType::StackChanged, Instance, Entry.InventoryIndex);
		if (RemainingQuantity == 0)
		{
			break;
		}
	}

	for (UTerItemInstance* NewInstance : NewInstances)
	{
		FTerInventoryEntry& Entry = InventoryEntries.AddDefaulted_GetRef();
		Entry.InventoryIndex = NextInventoryIndex++;
		Entry.ItemInstance = NewInstance;
		RemainingQuantity -= NewInstance->GetStackCount();
		BroadcastChange(ETerInventoryChangeType::Added, NewInstance, Entry.InventoryIndex);
	}

	ensure(RemainingQuantity == 0);
	return Quantity;
}

int32 UTerInventoryManagerComponent::RemoveItemDefinition(const UTerItemDefinition* ItemDefinition, const int32 Quantity)
{
	return RemoveItemDefinitionInternal(ItemDefinition, Quantity, false);
}

int32 UTerInventoryManagerComponent::RemoveGrantedItemForRollback(const UTerItemDefinition* ItemDefinition, const int32 Quantity)
{
	return RemoveItemDefinitionInternal(ItemDefinition, Quantity, true);
}

int32 UTerInventoryManagerComponent::RemoveItemDefinitionInternal(
	const UTerItemDefinition* ItemDefinition, const int32 Quantity, const bool bIsGrantRollback)
{
	if (!CanMutateInventory() || !IsValid(ItemDefinition) || Quantity <= 0)
	{
		return 0;
	}

	int32 QuantityToPrepare = Quantity;
	if (!bIsGrantRollback && ItemDefinition->IsRemovalBlocked())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot remove inventory item '%s': removal is blocked by the common row."), *GetNameSafe(ItemDefinition));
		return 0;
	}
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		if (Entry.ItemInstance && Entry.ItemInstance->GetDefinition() == ItemDefinition)
		{
			if (!PrepareItemForRemoval(Entry.ItemInstance))
			{
				UE_LOG(LogTer, Warning, TEXT("Cannot remove inventory item '%s': equipment could not be cleared."), *GetNameSafe(ItemDefinition));
				return 0;
			}
			QuantityToPrepare -= FMath::Min(QuantityToPrepare, Entry.ItemInstance->GetStackCount());
			if (QuantityToPrepare == 0)
			{
				break;
			}
		}
	}

	int32 RemainingQuantity = Quantity;
	for (int32 EntryArrayIndex = 0; EntryArrayIndex < InventoryEntries.Num() && RemainingQuantity > 0;)
	{
		const FTerInventoryEntry& Entry = InventoryEntries[EntryArrayIndex];
		if (!Entry.ItemInstance || Entry.ItemInstance->GetDefinition() != ItemDefinition)
		{
			++EntryArrayIndex;
			continue;
		}

		const int32 RemovedQuantity = FMath::Min(RemainingQuantity, Entry.ItemInstance->GetStackCount());
		RemainingQuantity -= RemovedQuantity;
		if (RemovedQuantity == Entry.ItemInstance->GetStackCount())
		{
			UTerItemInstance* RemovedInstance = Entry.ItemInstance;
			const int32 RemovedIndex = Entry.InventoryIndex;
			InventoryEntries.RemoveAt(EntryArrayIndex);
			BroadcastChange(ETerInventoryChangeType::Removed, RemovedInstance, RemovedIndex);
		}
		else
		{
			Entry.ItemInstance->SetStackCount(Entry.ItemInstance->GetStackCount() - RemovedQuantity);
			BroadcastChange(ETerInventoryChangeType::StackChanged, Entry.ItemInstance, Entry.InventoryIndex);
			++EntryArrayIndex;
		}
	}

	return Quantity - RemainingQuantity;
}

int32 UTerInventoryManagerComponent::RemoveItemByIndex(const int32 InventoryIndex, const int32 Quantity)
{
	if (!CanMutateInventory() || Quantity <= 0)
	{
		return 0;
	}

	const int32 EntryArrayIndex = InventoryEntries.IndexOfByPredicate(
		[InventoryIndex](const FTerInventoryEntry& Entry) { return Entry.InventoryIndex == InventoryIndex; });
	if (EntryArrayIndex == INDEX_NONE || !InventoryEntries[EntryArrayIndex].ItemInstance)
	{
		return 0;
	}

	FTerInventoryEntry& Entry = InventoryEntries[EntryArrayIndex];
	if (Entry.ItemInstance->GetDefinition()->IsRemovalBlocked())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot remove inventory index %d: removal is blocked by the common row."), InventoryIndex);
		return 0;
	}
	if (!PrepareItemForRemoval(Entry.ItemInstance))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot remove inventory index %d: equipment could not be cleared."), InventoryIndex);
		return 0;
	}
	const int32 RemovedQuantity = FMath::Min(Quantity, Entry.ItemInstance->GetStackCount());
	if (RemovedQuantity == Entry.ItemInstance->GetStackCount())
	{
		UTerItemInstance* RemovedInstance = Entry.ItemInstance;
		InventoryEntries.RemoveAt(EntryArrayIndex);
		BroadcastChange(ETerInventoryChangeType::Removed, RemovedInstance, InventoryIndex);
	}
	else
	{
		Entry.ItemInstance->SetStackCount(Entry.ItemInstance->GetStackCount() - RemovedQuantity);
		BroadcastChange(ETerInventoryChangeType::StackChanged, Entry.ItemInstance, InventoryIndex);
	}
	return RemovedQuantity;
}

int32 UTerInventoryManagerComponent::ConsumeItem(UTerItemInstance* ItemInstance, const int32 Count)
{
	if (!CanMutateInventory() || !IsValid(ItemInstance) || Count <= 0)
	{
		return 0;
	}
	if (ItemInstance->GetDefinition() && ItemInstance->GetDefinition()->IsRemovalBlocked())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot consume inventory item '%s': removal is blocked by the common row."), *GetNameSafe(ItemInstance));
		return 0;
	}

	const int32 EntryArrayIndex = InventoryEntries.IndexOfByPredicate(
		[ItemInstance](const FTerInventoryEntry& Entry) { return Entry.ItemInstance == ItemInstance; });
	if (EntryArrayIndex == INDEX_NONE || ItemInstance->GetStackCount() < Count)
	{
		return 0;
	}

	FTerInventoryEntry& Entry = InventoryEntries[EntryArrayIndex];
	if (ItemInstance->GetStackCount() == Count)
	{
		if (!PrepareItemForRemoval(ItemInstance))
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot consume inventory item '%s': equipment could not be cleared."), *GetNameSafe(ItemInstance));
			return 0;
		}

		const int32 RemovedIndex = Entry.InventoryIndex;
		InventoryEntries.RemoveAt(EntryArrayIndex);
		BroadcastChange(ETerInventoryChangeType::Removed, ItemInstance, RemovedIndex);
	}
	else
	{
		ItemInstance->SetStackCount(ItemInstance->GetStackCount() - Count);
		BroadcastChange(ETerInventoryChangeType::StackChanged, ItemInstance, Entry.InventoryIndex);
	}
	return Count;
}

int32 UTerInventoryManagerComponent::GetQuantityByDefinition(const UTerItemDefinition* ItemDefinition) const
{
	int32 Quantity = 0;
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		if (Entry.ItemInstance && Entry.ItemInstance->GetDefinition() == ItemDefinition)
		{
			Quantity += Entry.ItemInstance->GetStackCount();
		}
	}
	return Quantity;
}

TArray<UTerItemInstance*> UTerInventoryManagerComponent::GetItemsByDefinition(const UTerItemDefinition* ItemDefinition) const
{
	TArray<UTerItemInstance*> Result;
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		if (Entry.ItemInstance && Entry.ItemInstance->GetDefinition() == ItemDefinition)
		{
			Result.Add(Entry.ItemInstance);
		}
	}
	return Result;
}

bool UTerInventoryManagerComponent::ContainsItem(const UTerItemInstance* ItemInstance) const
{
	return IsValid(ItemInstance) && InventoryEntries.ContainsByPredicate(
		[ItemInstance](const FTerInventoryEntry& Entry) { return Entry.ItemInstance == ItemInstance; });
}

UTerItemInstance* UTerInventoryManagerComponent::FindItemByIndex(const int32 InventoryIndex) const
{
	const FTerInventoryEntry* Entry = InventoryEntries.FindByPredicate(
		[InventoryIndex](const FTerInventoryEntry& Candidate) { return Candidate.InventoryIndex == InventoryIndex; });
	return Entry ? Entry->ItemInstance : nullptr;
}

UTerItemInstance* UTerInventoryManagerComponent::FindItemByInstanceId(const FGuid& InstanceId) const
{
	const FTerInventoryEntry* Entry = InventoryEntries.FindByPredicate(
		[&InstanceId](const FTerInventoryEntry& Candidate)
		{
			return Candidate.ItemInstance && Candidate.ItemInstance->GetInstanceId() == InstanceId;
		});
	return Entry ? Entry->ItemInstance : nullptr;
}

const UTerItemDefinition* UTerInventoryManagerComponent::FindPreparedItemDefinitionByInstanceId(const FGuid& InstanceId) const
{
	const FPreparedInventoryEntry* Entry = PreparedInventoryEntries.FindByPredicate(
		[&InstanceId](const FPreparedInventoryEntry& Candidate) { return Candidate.InstanceId == InstanceId; });
	return Entry ? Entry->Definition.Get() : nullptr;
}

TArray<UTerItemInstance*> UTerInventoryManagerComponent::GetItemsByCategory(const FGameplayTag ItemCategory, const bool bExactMatch) const
{
	TArray<UTerItemInstance*> Result;
	if (!ItemCategory.IsValid())
	{
		return Result;
	}

	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		UTerItemInstance* Instance = Entry.ItemInstance;
		const UTerItemDefinition* Definition = Instance ? Instance->GetDefinition() : nullptr;
		if (Definition && (bExactMatch ? Definition->ItemCategory.MatchesTagExact(ItemCategory) : Definition->ItemCategory.MatchesTag(ItemCategory)))
		{
			Result.Add(Instance);
		}
	}
	return Result;
}

bool UTerInventoryManagerComponent::DropItem(UTerItemInstance* ItemInstance, int32 Quantity)
{
	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	const UTerItemDefinition* Definition = IsValid(ItemInstance) ? ItemInstance->GetDefinition() : nullptr;
	if (!CanMutateInventory() || !Pawn || !ContainsItem(ItemInstance) || !Definition ||
		Quantity < 1 || Quantity > ItemInstance->GetStackCount() || Definition->IsRemovalBlocked() ||
		!ItemInstance->GetRuntimeState().IsEmpty() || !Definition->FindFragment<UTerItemFragment_Pickup>())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot drop '%s': invalid owner, quantity, pickup capability, or removal/state restriction."), *GetNameSafe(ItemInstance));
		return false;
	}
	UClass* PickupClass = DefaultPickupActorClass ? DefaultPickupActorClass.Get() : ATerItemPickupActor::StaticClass();
	if (PickupClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot drop item: pickup class '%s' is not spawnable."), *GetNameSafe(PickupClass));
		return false;
	}
	UTerEquipmentManagerComponent* Equipment = PlayerState->GetEquipmentManagerComponent();
	if (ItemInstance->IsEquipped())
	{
		bool bUnequipped = false;
		if (Equipment)
		{
			for (const FTerEquipmentSlotLayout& Layout : Equipment->SlotLayout)
			{
				for (int32 Index = 0; Index < Layout.SlotCount; ++Index)
				{
					const FTerEquipmentSlot Slot(Layout.SlotType, Index);
					if (Equipment->GetEquippedItem(Slot) == ItemInstance)
					{
						bUnequipped = Equipment->UnequipItem(ItemInstance, Slot);
						break;
					}
				}
				if (bUnequipped)
				{
					break;
				}
			}
		}
		if (!bUnequipped || ItemInstance->IsEquipped())
		{
			return false;
		}
	}
	const int32 EntryIndex = InventoryEntries.IndexOfByPredicate([ItemInstance](const FTerInventoryEntry& Entry)
	{
		return Entry.ItemInstance == ItemInstance;
	});
	if (EntryIndex == INDEX_NONE || Quantity > ItemInstance->GetStackCount())
	{
		return false;
	}
	const FTerInventoryEntry OriginalEntry = InventoryEntries[EntryIndex];
	const int32 OriginalStack = ItemInstance->GetStackCount();
	const FTransform SpawnTransform(Pawn->GetActorRotation(), Pawn->GetActorLocation());
	TStrongObjectPtr<UTerItemInstance> RetainedItem(ItemInstance);
	if (RemoveItemByIndex(OriginalEntry.InventoryIndex, Quantity) != Quantity)
	{
		return false;
	}
	if (ATerItemPickupActor::SpawnPickup(this, PickupClass, const_cast<UTerItemDefinition*>(Definition), Quantity, SpawnTransform))
	{
		return true;
	}
	// A failed world spawn must not lose the stack or replace its identity/index.
	ItemInstance->SetStackCount(OriginalStack);
	const bool bStillOwned = ContainsItem(ItemInstance);
	if (!bStillOwned)
	{
		InventoryEntries.Insert(OriginalEntry, FMath::Min(EntryIndex, InventoryEntries.Num()));
	}
	BroadcastChange(bStillOwned ? ETerInventoryChangeType::StackChanged : ETerInventoryChangeType::Added,
		ItemInstance, OriginalEntry.InventoryIndex);
	UE_LOG(LogTer, Warning, TEXT("Pickup spawn failed for '%s'; restored the original inventory stack. Any completed unequip remains applied."), *GetNameSafe(Definition));
	return false;
}

bool UTerInventoryManagerComponent::CanMutateInventory() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

bool UTerInventoryManagerComponent::PrepareItemForRemoval(UTerItemInstance* ItemInstance) const
{
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerEquipmentManagerComponent* EquipmentManager = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
	if (!EquipmentManager)
	{
		return ItemInstance && !ItemInstance->IsEquipped();
	}
	return EquipmentManager->RemoveItemEquipment(ItemInstance);
}

void UTerInventoryManagerComponent::BroadcastChange(
	const ETerInventoryChangeType ChangeType,
	UTerItemInstance* ItemInstance,
	const int32 InventoryIndex)
{
	if (ChangeType == ETerInventoryChangeType::Added)
	{
		AddPickupPreload(ItemInstance ? ItemInstance->GetDefinition() : nullptr);
	}
	else if (ChangeType == ETerInventoryChangeType::Removed)
	{
		RefreshPickupPreloads();
	}
	OnInventoryChanged.Broadcast(ChangeType, ItemInstance, InventoryIndex);
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerInventoryChangedMessage Message;
		Message.PlayerState = Cast<ATerPlayerState>(GetOwner());
		Message.ChangeType = ChangeType;
		Message.ItemInstance = ItemInstance;
		Message.InventoryIndex = InventoryIndex;
		Message.StackCount = ChangeType != ETerInventoryChangeType::Removed && ItemInstance ? ItemInstance->GetStackCount() : 0;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerItemTags::Message_InventoryChanged, Message);
	}
}

void UTerInventoryManagerComponent::AddPickupPreload(const UTerItemDefinition* ItemDefinition)
{
	const FPrimaryAssetId ItemId = ItemDefinition ? ItemDefinition->GetPrimaryAssetId() : FPrimaryAssetId();
	if (!ItemId.IsValid() || PickupPreloadHandles.Contains(ItemId))
	{
		return;
	}

	// Load the bundle's paths through a private handle. Changing AssetManager bundle state here would replace or
	// cancel the Equipped state that EquipmentManager requests for the same definition.
	TArray<FSoftObjectPath> PickupAssets;
	for (const FTopLevelAssetPath& AssetPath : UTerAssetManager::Get().GetAssetBundleEntry(ItemId, FTerBundles::Pickup).AssetPaths)
	{
		PickupAssets.Emplace(AssetPath);
	}
	PickupPreloadHandles.Add(ItemId, PickupAssets.IsEmpty()
		? nullptr
		: UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(PickupAssets)));
}

void UTerInventoryManagerComponent::RefreshPickupPreloads()
{
	TSet<FPrimaryAssetId> HeldItemIds;
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		if (const UTerItemDefinition* Definition = Entry.ItemInstance ? Entry.ItemInstance->GetDefinition() : nullptr)
		{
			HeldItemIds.Add(Definition->GetPrimaryAssetId());
			AddPickupPreload(Definition);
		}
	}

	for (auto It = PickupPreloadHandles.CreateIterator(); It; ++It)
	{
		if (!HeldItemIds.Contains(It.Key()))
		{
			if (It.Value().IsValid())
			{
				It.Value()->ReleaseHandle();
			}
			It.RemoveCurrent();
		}
	}
}

void UTerInventoryManagerComponent::ReleasePickupPreloads()
{
	for (const TPair<FPrimaryAssetId, TSharedPtr<FStreamableHandle>>& Pair : PickupPreloadHandles)
	{
		if (Pair.Value.IsValid())
		{
			Pair.Value->ReleaseHandle();
		}
	}
	PickupPreloadHandles.Reset();
}

void UTerInventoryManagerComponent::BeginPlay()
{
	Super::BeginPlay();

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (CanMutateInventory() && GameInstance)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->RegisterSaveSectionParticipant(this);
	}
}

void UTerInventoryManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->UnregisterSaveSectionParticipant(this);
	}
	DiscardPreparedSaveData();
	ReleasePickupPreloads();
	Super::EndPlay(EndPlayReason);
}

FName UTerInventoryManagerComponent::GetSaveCategory() const
{
	return FName(TEXT("Items"));
}

FName UTerInventoryManagerComponent::GetSaveSectionName() const
{
	return FName(TEXT("Inventory"));
}

int32 UTerInventoryManagerComponent::GetSaveSectionVersion() const
{
	return 2;
}

int32 UTerInventoryManagerComponent::GetSaveLoadPriority() const
{
	return 100;
}

bool UTerInventoryManagerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerInventorySaveData SaveData;
	SaveData.NextInventoryIndex = NextInventoryIndex;
	SaveData.Entries.Reserve(InventoryEntries.Num());
	for (const FTerInventoryEntry& Entry : InventoryEntries)
	{
		const UTerItemInstance* ItemInstance = Entry.ItemInstance;
		const UTerItemDefinition* Definition = ItemInstance ? ItemInstance->GetDefinition() : nullptr;
		if (!ItemInstance || !Definition || !Definition->GetPrimaryAssetId().IsValid() || !ItemInstance->GetInstanceId().IsValid())
		{
			OutError = FString::Printf(TEXT("Inventory entry %d is invalid."), Entry.InventoryIndex);
			return false;
		}

		FTerInventorySaveEntry& SaveEntry = SaveData.Entries.AddDefaulted_GetRef();
		SaveEntry.PrimaryAssetId = Definition->GetPrimaryAssetId().ToString();
		SaveEntry.InstanceId = ItemInstance->GetInstanceId().ToString(EGuidFormats::DigitsWithHyphens);
		SaveEntry.StackCount = ItemInstance->GetStackCount();
		SaveEntry.InventoryIndex = Entry.InventoryIndex;
		SaveEntry.RuntimeState = ItemInstance->GetRuntimeState();
	}
	return FTerSaveSectionSerialization::StructToJson(FTerInventorySaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerInventoryManagerComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (bResetToDefault) return true;
	FTerInventorySaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerInventorySaveData::StaticStruct(), &SaveData, OutError)) return false;
	for (const FTerInventorySaveEntry& Entry : SaveData.Entries)
	{
		const FPrimaryAssetId DefinitionId = FPrimaryAssetId::FromString(Entry.PrimaryAssetId);
		const FSoftObjectPath Path = UTerAssetManager::Get().GetPrimaryAssetPath(DefinitionId);
		if (!DefinitionId.IsValid() || !Path.IsValid())
		{
			OutError = FString::Printf(TEXT("Inventory definition '%s' is not registered."), *Entry.PrimaryAssetId);
			return false;
		}
		OutRequests.RequiredPaths.AddUnique(Path);
	}
	return true;
}

bool UTerInventoryManagerComponent::MigrateSaveData(const int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	if (FromVersion != 1)
	{
		OutError = FString::Printf(TEXT("Unsupported Inventory migration from version %d."), FromVersion);
		return false;
	}
	FTerInventorySaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(InOutDataJson, FTerInventorySaveData::StaticStruct(), &SaveData, OutError))
	{
		return false;
	}
	for (auto& Entry : SaveData.Entries)
	{
		// v1 has no runtime state. Creation hooks supply defaults during Prepare.
		Entry.RuntimeState.Reset();
	}
	return FTerSaveSectionSerialization::StructToJson(FTerInventorySaveData::StaticStruct(), &SaveData, InOutDataJson, OutError);
}

bool UTerInventoryManagerComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	bHasPreparedSaveData = true;
	if (bResetToDefault)
	{
		return true;
	}

	FTerInventorySaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerInventorySaveData::StaticStruct(), &SaveData, OutError))
	{
		return false;
	}

	PreparedNextInventoryIndex = SaveData.NextInventoryIndex;
	if (PreparedNextInventoryIndex < 0)
	{
		OutError = TEXT("NextInventoryIndex must be a non-negative int32.");
		return false;
	}

	TSet<FGuid> InstanceIds;
	TSet<int32> InventoryIndices;
	int32 HighestInventoryIndex = INDEX_NONE;
	for (int32 EntryArrayIndex = 0; EntryArrayIndex < SaveData.Entries.Num(); ++EntryArrayIndex)
	{
		const FTerInventorySaveEntry& SaveEntry = SaveData.Entries[EntryArrayIndex];
		FPreparedInventoryEntry& PreparedEntry = PreparedInventoryEntries.AddDefaulted_GetRef();
		if (SaveEntry.PrimaryAssetId.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Entries[%d].PrimaryAssetId is missing."), EntryArrayIndex);
			return false;
		}
		if (!FGuid::Parse(SaveEntry.InstanceId, PreparedEntry.InstanceId) || !PreparedEntry.InstanceId.IsValid())
		{
			OutError = FString::Printf(TEXT("Entries[%d].InstanceId must be a valid GUID."), EntryArrayIndex);
			return false;
		}

		PreparedEntry.StackCount = SaveEntry.StackCount;
		PreparedEntry.InventoryIndex = SaveEntry.InventoryIndex;
		const FPrimaryAssetId DefinitionId = FPrimaryAssetId::FromString(SaveEntry.PrimaryAssetId);
		PreparedEntry.Definition = TerInventoryManagerComponentPrivate::FindLoadedItemDefinition(DefinitionId);
		if (!PreparedEntry.Definition)
		{
			OutError = FString::Printf(TEXT("Entries[%d].PrimaryAssetId '%s' is not a registered ItemDefinition."), EntryArrayIndex, *SaveEntry.PrimaryAssetId);
			return false;
		}
		if (PreparedEntry.StackCount < 1 || PreparedEntry.StackCount > PreparedEntry.Definition->GetMaxStackCount())
		{
			OutError = FString::Printf(TEXT("Entries[%d].StackCount must be in [1, %d]."), EntryArrayIndex, PreparedEntry.Definition->GetMaxStackCount());
			return false;
		}
		if (PreparedEntry.InventoryIndex < 0)
		{
			OutError = FString::Printf(TEXT("Entries[%d].InventoryIndex must be non-negative."), EntryArrayIndex);
			return false;
		}
		if (InstanceIds.Contains(PreparedEntry.InstanceId))
		{
			OutError = FString::Printf(TEXT("Entries[%d].InstanceId is duplicated."), EntryArrayIndex);
			return false;
		}
		if (InventoryIndices.Contains(PreparedEntry.InventoryIndex))
		{
			OutError = FString::Printf(TEXT("Entries[%d].InventoryIndex is duplicated."), EntryArrayIndex);
			return false;
		}

		InstanceIds.Add(PreparedEntry.InstanceId);
		UTerItemInstance* StagedInstance = UTerItemInstance::CreateForRestore(
			this, PreparedEntry.Definition, PreparedEntry.StackCount, PreparedEntry.InstanceId);
		if (!StagedInstance)
		{
			OutError = FString::Printf(TEXT("Entries[%d] could not initialize Fragment RuntimeState."), EntryArrayIndex);
			return false;
		}
		PreparedItemInstances.Add(StagedInstance);
		if (!StagedInstance->RestoreRuntimeState(SaveEntry.RuntimeState, OutError))
		{
			return false;
		}
		InventoryIndices.Add(PreparedEntry.InventoryIndex);
		HighestInventoryIndex = FMath::Max(HighestInventoryIndex, PreparedEntry.InventoryIndex);
	}

	if (PreparedNextInventoryIndex <= HighestInventoryIndex)
	{
		OutError = TEXT("NextInventoryIndex must be greater than every InventoryIndex.");
		return false;
	}

	return true;
}

bool UTerInventoryManagerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedSaveData)
	{
		OutError = TEXT("Inventory data was not prepared.");
		return false;
	}
	return true;
}

void UTerInventoryManagerComponent::ApplyPreparedSaveData()
{
	check(bHasPreparedSaveData);
	check(PreparedItemInstances.Num() == PreparedInventoryEntries.Num());
	// Transactional restoration replaces the snapshot, not a player removal/consumption action.
	// Removal-blocked items therefore do not prevent restoring a save.
	const TArray<FTerInventoryEntry> PreviousEntries = MoveTemp(InventoryEntries);
	InventoryEntries.Reset();
	for (const FTerInventoryEntry& Entry : PreviousEntries)
	{
		BroadcastChange(ETerInventoryChangeType::Removed, Entry.ItemInstance, Entry.InventoryIndex);
	}
	NextInventoryIndex = PreparedNextInventoryIndex;
	for (int32 Index = 0; Index < PreparedInventoryEntries.Num(); ++Index)
	{
		const FPreparedInventoryEntry& PreparedEntry = PreparedInventoryEntries[Index];
		UTerItemInstance* ItemInstance = PreparedItemInstances[Index];
		FTerInventoryEntry& Entry = InventoryEntries.AddDefaulted_GetRef();
		Entry.InventoryIndex = PreparedEntry.InventoryIndex;
		Entry.ItemInstance = ItemInstance;
		BroadcastChange(ETerInventoryChangeType::Added, ItemInstance, Entry.InventoryIndex);
	}
	// The reset above removed entries without Removed notifications.
	RefreshPickupPreloads();
}

void UTerInventoryManagerComponent::DiscardPreparedSaveData()
{
	PreparedInventoryEntries.Reset();
	PreparedItemInstances.Reset();
	PreparedNextInventoryIndex = 0;
	bHasPreparedSaveData = false;
}
