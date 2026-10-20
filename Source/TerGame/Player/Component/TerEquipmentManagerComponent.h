// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerEquipmentManagerComponent.generated.h"

class UTerEquipmentDefinition;
class UTerEquipmentInstance;
class UTerItemDefinition;
class UTerItemInstance;
struct FStreamableHandle;

USTRUCT()
struct TERGAME_API FTerEquipmentSaveEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FString Slot;

	UPROPERTY()
	FString InstanceId;
};

USTRUCT()
struct TERGAME_API FTerEquipmentSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerEquipmentSaveEntry> Entries;
};

/** PlayerState-owned equipment state and application entry point. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEquipmentManagerComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	/** Loads and equips an ItemInstance owned by this player's InventoryManager. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool EquipItem(UTerItemInstance* ItemInstance);

	/** Cancels this item's pending equip or clears it from its committed slot. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool UnequipItem(UTerItemInstance* ItemInstance);

	/** Loads an item's Equipped bundle and commits it only after the new equipment is ready. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool ApplyItemDefinition(const UTerItemDefinition* ItemDefinition);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool ClearEquipment(ETerEquipmentSlot EquipmentSlot);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentDefinition* GetEquipmentDefinition(ETerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemDefinition* GetItemDefinition(ETerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentInstance* GetEquipmentInstance(ETerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemInstance* GetEquippedItem(ETerEquipmentSlot EquipmentSlot) const;

	/** Reapplies all loaded equipment definitions to the current pawn's presentation component. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	void RefreshEquipmentPresentation();

private:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual int32 GetSaveLoadPriority() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

	struct FPreparedEquipmentEntry
	{
		ETerEquipmentSlot EquipmentSlot = ETerEquipmentSlot::None;
		FGuid ItemInstanceId;
		TObjectPtr<const UTerItemDefinition> ItemDefinition;
	};

	bool BeginApplyItem(const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance);
	void HandleItemDefinitionLoaded(TSharedPtr<FStreamableHandle> LoadHandle, ETerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	void HandleItemDefinitionLoadCanceled(TSharedPtr<FStreamableHandle> LoadHandle, ETerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	bool CommitLoadedItemDefinition(ETerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance);
	bool RemoveCommittedEquipment(ETerEquipmentSlot EquipmentSlot);
	bool ApplyEquipmentPresentation(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentInstance* EquipmentInstance);
	void CancelEquipmentLoad(ETerEquipmentSlot EquipmentSlot);
	void ReleaseCompletedEquipmentLoad(ETerEquipmentSlot EquipmentSlot);
	void SetEquipmentSlotTag(ETerEquipmentSlot EquipmentSlot, bool bEquipped);
	bool ResolveEquippedItemForSaveLoad(ETerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition, FString& OutError) const;
	void ResetEquipmentForSaveLoad();
	static FGameplayTag GetEquippedTagForSlot(ETerEquipmentSlot EquipmentSlot);

	class UTerWeaponPresentationComponent* GetCurrentWeaponPresentationComponent() const;

	/** PlayerState-owned equipment committed after its Equipped bundle is ready. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>> EquipmentInstances;

	/** Pending replacements retain the current equipment until their bundle finishes loading successfully. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<const UTerItemDefinition>> PendingItemDefinitions;

	/** Optional only for the temporary direct-Definition path. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<UTerItemInstance>> PendingItemInstances;

	TMap<ETerEquipmentSlot, uint32> EquipmentLoadRevisions;
	TMap<ETerEquipmentSlot, TSharedPtr<FStreamableHandle>> EquipmentLoadHandles;

	mutable TArray<FPreparedEquipmentEntry> PreparedEquipmentEntries;
	bool bHasPreparedSaveData = false;
};
