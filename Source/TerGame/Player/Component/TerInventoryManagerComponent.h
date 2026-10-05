// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TerInventoryManagerComponent.generated.h"

class UTerItemDefinition;
class UTerItemInstance;

USTRUCT(BlueprintType)
struct TERGAME_API FTerInventoryEntry
{
	GENERATED_BODY()

public:
	int32 GetInventoryIndex() const { return InventoryIndex; }

	UTerItemInstance* GetItemInstance() const { return ItemInstance; }

private:
	friend class UTerInventoryManagerComponent;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Inventory", meta=(AllowPrivateAccess="true"))
	int32 InventoryIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Inventory", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerItemInstance> ItemInstance;
};

UENUM(BlueprintType)
enum class ETerInventoryChangeType : uint8
{
	Added,
	StackChanged,
	Removed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FTerInventoryChanged,
	ETerInventoryChangeType, ChangeType,
	UTerItemInstance*, ItemInstance,
	int32, InventoryIndex);

/** PlayerState-owned container for ItemInstances. Replication and persistence are intentionally deferred. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerInventoryManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Adds all requested items, filling the oldest compatible stacks before creating new stacks. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 AddItemDefinition(const UTerItemDefinition* ItemDefinition, int32 Quantity = 1);

	/** Removes from the oldest stacks matching the definition. Returns the quantity actually removed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 RemoveItemDefinition(const UTerItemDefinition* ItemDefinition, int32 Quantity = 1);

	/** Removes from one inventory entry. Returns the quantity actually removed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 RemoveItemByIndex(int32 InventoryIndex, int32 Quantity = 1);

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	int32 GetQuantityByDefinition(const UTerItemDefinition* ItemDefinition) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<UTerItemInstance*> GetItemsByDefinition(const UTerItemDefinition* ItemDefinition) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	bool ContainsItem(const UTerItemInstance* ItemInstance) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	UTerItemInstance* FindItemByIndex(int32 InventoryIndex) const;

	/** Parent category tags include their child categories unless bExactMatch is true. */
	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<UTerItemInstance*> GetItemsByCategory(FGameplayTag ItemCategory, bool bExactMatch = false) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<FTerInventoryEntry> GetInventoryEntries() const { return InventoryEntries; }

	UPROPERTY(BlueprintAssignable, Category="Ter|Inventory")
	FTerInventoryChanged OnInventoryChanged;

private:
	bool CanMutateInventory() const;
	bool PrepareItemForRemoval(UTerItemInstance* ItemInstance) const;
	void BroadcastChange(ETerInventoryChangeType ChangeType, UTerItemInstance* ItemInstance, int32 InventoryIndex);

	UPROPERTY(Transient)
	TArray<FTerInventoryEntry> InventoryEntries;

	UPROPERTY(Transient)
	int32 NextInventoryIndex = 0;
};
