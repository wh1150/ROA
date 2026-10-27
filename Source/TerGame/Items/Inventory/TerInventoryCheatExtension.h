// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/CheatManager.h"
#include "TerInventoryCheatExtension.generated.h"

class UTerInventoryManagerComponent;
class UTerItemDefinition;

/** Development-only inventory commands. Item selectors accept asset names (DA_Common_AttackPower) or full PrimaryAssetIds. */
UCLASS()
class TERGAME_API UTerInventoryCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	UFUNCTION(Exec)
	void TerInventoryEquipIndex(const FString& InventoryIndex, const FString& Slot = TEXT(""));

	UFUNCTION(Exec)
	void TerInventoryUnequipIndex(const FString& InventoryIndex);

	UFUNCTION(Exec)
	void TerInventoryAdd(const FString& ItemPrimaryAssetId, int32 Quantity = 1);

	UFUNCTION(Exec)
	void TerInventoryRemove(const FString& ItemPrimaryAssetId, int32 Quantity = 1);

	UFUNCTION(Exec)
	void TerInventoryRemoveIndex(int32 InventoryIndex, int32 Quantity = 1);

	UFUNCTION(Exec)
	void TerInventoryUseIndex(int32 InventoryIndex);

	UFUNCTION(Exec)
	void TerInventoryUpgradeChargeIndex(int32 InventoryIndex);

	UFUNCTION(Exec)
	void TerQuickBarAssign(int32 SlotIndex, int32 InventoryIndex);

	UFUNCTION(Exec)
	void TerQuickBarClear(int32 SlotIndex);

	UFUNCTION(Exec)
	void TerInventoryDump();

	UFUNCTION(Exec)
	void TerInventoryInfo(const FString& InventoryIndex);

private:
	UTerInventoryManagerComponent* GetInventoryManager() const;
	UTerItemDefinition* LoadItemDefinition(const FString& ItemPrimaryAssetId) const;
};
