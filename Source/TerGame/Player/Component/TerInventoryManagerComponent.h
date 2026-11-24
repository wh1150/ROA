// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Save/TerSaveSectionParticipant.h"
#include "Items/TerItemRuntimeState.h"
#include "TerInventoryManagerComponent.generated.h"

class UTerItemDefinition;
class UTerItemInstance;
struct FStreamableHandle;
class ATerItemPickupActor;

USTRUCT()
struct TERGAME_API FTerInventorySaveEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FString PrimaryAssetId;

	UPROPERTY()
	FString InstanceId;

	UPROPERTY()
	int32 StackCount = 1;

	UPROPERTY()
	int32 InventoryIndex = INDEX_NONE;

	UPROPERTY()
	TArray<TInstancedStruct<FTerItemRuntimeState>> RuntimeState;
};

USTRUCT()
struct TERGAME_API FTerInventorySaveData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 NextInventoryIndex = 0;

	UPROPERTY()
	TArray<FTerInventorySaveEntry> Entries;
};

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

/** PlayerState-owned container for ItemInstances. Persistence is supported; replication remains deferred. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerInventoryManagerComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	/** Adds all requested items, filling the oldest compatible stacks before creating new stacks. Returns Quantity or 0; never partially adds. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 AddItemDefinition(const UTerItemDefinition* ItemDefinition, int32 Quantity = 1);

	/** Removes from the oldest stacks matching the definition. Returns the quantity actually removed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 RemoveItemDefinition(const UTerItemDefinition* ItemDefinition, int32 Quantity = 1);

	/** Removes from one inventory entry. Returns the quantity actually removed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 RemoveItemByIndex(int32 InventoryIndex, int32 Quantity = 1);

	/** Consumes only the specified instance. Returns Count on success or 0 without partial consumption. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	int32 ConsumeItem(UTerItemInstance* ItemInstance, int32 Count = 1);

	/** Removes an exact quantity and spawns a pickup at the owning player's pawn. Stateful items are rejected. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Inventory")
	bool DropItem(UTerItemInstance* ItemInstance, int32 Quantity = 1);

	/** Null uses the native generic pickup class. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Inventory")
	TSubclassOf<ATerItemPickupActor> DefaultPickupActorClass;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	int32 GetQuantityByDefinition(const UTerItemDefinition* ItemDefinition) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<UTerItemInstance*> GetItemsByDefinition(const UTerItemDefinition* ItemDefinition) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	bool ContainsItem(const UTerItemInstance* ItemInstance) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	UTerItemInstance* FindItemByIndex(int32 InventoryIndex) const;

	UTerItemInstance* FindItemByInstanceId(const FGuid& InstanceId) const;

	/** Parent category tags include their child categories unless bExactMatch is true. */
	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<UTerItemInstance*> GetItemsByCategory(FGameplayTag ItemCategory, bool bExactMatch = false) const;

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	TArray<FTerInventoryEntry> GetInventoryEntries() const { return InventoryEntries; }

	UPROPERTY(BlueprintAssignable, Category="Ter|Inventory")
	FTerInventoryChanged OnInventoryChanged;

private:
	friend class UTerEquipmentManagerComponent;
	friend class UTerInteractionAction_Pickup;

	/** Reverses a pickup grant; only the common-row removal restriction is bypassed. */
	int32 RemoveGrantedItemForRollback(const UTerItemDefinition* ItemDefinition, int32 Quantity);
	int32 RemoveItemDefinitionInternal(const UTerItemDefinition* ItemDefinition, int32 Quantity, bool bIsGrantRollback);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual int32 GetSaveLoadPriority() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError) override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

	struct FPreparedInventoryEntry
	{
		TObjectPtr<const UTerItemDefinition> Definition;
		FGuid InstanceId;
		int32 StackCount = 1;
		int32 InventoryIndex = INDEX_NONE;
	};

	bool CanMutateInventory() const;
	const UTerItemDefinition* FindPreparedItemDefinitionByInstanceId(const FGuid& InstanceId) const;
	bool PrepareItemForRemoval(UTerItemInstance* ItemInstance) const;
	void BroadcastChange(ETerInventoryChangeType ChangeType, UTerItemInstance* ItemInstance, int32 InventoryIndex);
	/** Keeps the Pickup bundle of every held definition resident so dropping it never loads synchronously. */
	void AddPickupPreload(const UTerItemDefinition* ItemDefinition);
	void RefreshPickupPreloads();
	void ReleasePickupPreloads();

	UPROPERTY(Transient)
	TArray<FTerInventoryEntry> InventoryEntries;

	/** Null when the definition has no Pickup bundle. Independent of AssetManager bundle state, which Equipment owns. */
	TMap<FPrimaryAssetId, TSharedPtr<FStreamableHandle>> PickupPreloadHandles;
	/** GC-owned staging only; live inventory is replaced after all sections validate. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerItemInstance>> PreparedItemInstances;

	UPROPERTY(Transient)
	int32 NextInventoryIndex = 0;

	TArray<FPreparedInventoryEntry> PreparedInventoryEntries;
	int32 PreparedNextInventoryIndex = 0;
	bool bHasPreparedSaveData = false;
};
