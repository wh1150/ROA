// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerInventoryManagerComponent.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInventoryManagerComponent)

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
	if (!CanMutateInventory() || !IsValid(ItemDefinition) || Quantity <= 0)
	{
		return 0;
	}

	int32 QuantityToPrepare = Quantity;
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
	return EquipmentManager->UnequipItem(ItemInstance);
}

void UTerInventoryManagerComponent::BroadcastChange(
	const ETerInventoryChangeType ChangeType,
	UTerItemInstance* ItemInstance,
	const int32 InventoryIndex)
{
	OnInventoryChanged.Broadcast(ChangeType, ItemInstance, InventoryIndex);
}
