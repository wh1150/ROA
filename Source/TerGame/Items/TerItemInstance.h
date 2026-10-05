
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerItemInstance.generated.h"

class UTerItemDefinition;
class UTerEquipmentManagerComponent;
class UTerInventoryManagerComponent;

UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerItemInstance : public UObject
{
	GENERATED_BODY()

public:
	static UTerItemInstance* Create(UObject* Outer, const UTerItemDefinition* Definition, int32 StackCount = 1);

	UFUNCTION(BlueprintPure, Category="Item")
	const UTerItemDefinition* GetDefinition() const { return Definition; }

	UFUNCTION(BlueprintPure, Category="Item")
	int32 GetStackCount() const { return StackCount; }

	UFUNCTION(BlueprintPure, Category="Item")
	const FGuid& GetInstanceId() const { return InstanceId; }

	/** Runtime equipment state. The EquipmentManager is the authority for changing this value. */
	UFUNCTION(BlueprintPure, Category="Item")
	bool IsEquipped() const { return bEquipped; }

private:
	static UTerItemInstance* CreateForRestore(UObject* Outer, const UTerItemDefinition* Definition, int32 StackCount, const FGuid& InstanceId);
	bool SetStackCount(int32 NewStackCount);
	void SetEquipped(bool bInEquipped) { bEquipped = bInEquipped; }

	friend class UTerEquipmentManagerComponent;
	friend class UTerInventoryManagerComponent;

	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> Definition;

	UPROPERTY()
	int32 StackCount = 1;

	UPROPERTY()
	FGuid InstanceId;

	UPROPERTY(Transient)
	bool bEquipped = false;
};
