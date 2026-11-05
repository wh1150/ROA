
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Items/TerItemRuntimeState.h"
#include "Items/TerItemActionTypes.h"
#include "TerItemInstance.generated.h"

class UTerItemDefinition;
class UTerItemFragment;
class UTerEquipmentManagerComponent;
class UTerInventoryManagerComponent;
class UAbilitySystemComponent;

UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerItemInstance : public UObject
{
	GENERATED_BODY()

public:
	/** UI actions require no ASC. Non-UI actions query the supplied ASC's granted specs. */
	UFUNCTION(BlueprintCallable, Category="Item|Action")
	TArray<FTerItemAction> GetActions(UAbilitySystemComponent* AbilitySystem, const FTerItemActionContext& Context) const;

	/** Sends only declared non-UI actions. UI actions use their system's explicit API. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Item|Action")
	bool RequestAction(UAbilitySystemComponent* AbilitySystem, FGameplayTag ActionTag);

	UFUNCTION(BlueprintCallable, Category="Item|Info")
	TArray<FTerItemInfoRow> GetInfoRows() const;

	/** Supply EquipmentManager's info context to resolve slot names from that player's layout. */
	UFUNCTION(BlueprintCallable, Category="Item|Info")
	TArray<FTerItemInfoRow> GetInfoRowsWithContext(const FTerItemInfoContext& Context) const;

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

	template <typename StateType>
	const StateType* FindRuntimeState() const
	{
		for (const auto& State : RuntimeState)
		{
			if (State.GetScriptStruct() == StateType::StaticStruct())
			{
				return State.template GetPtr<StateType>();
			}
		}
		return nullptr;
	}

	/** Only existing, Fragment-declared types can be modified; no untyped numeric injection. */
	template <typename StateType>
	StateType* FindMutableRuntimeState()
	{
		for (auto& State : RuntimeState)
		{
			if (State.GetScriptStruct() == StateType::StaticStruct())
			{
				return State.template GetMutablePtr<StateType>();
			}
		}
		return nullptr;
	}

	const TArray<TInstancedStruct<FTerItemRuntimeState>>& GetRuntimeState() const { return RuntimeState; }

private:
	static UTerItemInstance* CreateForRestore(UObject* Outer, const UTerItemDefinition* Definition,
		int32 StackCount, const FGuid& InstanceId,
		const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates);
	bool SetStackCount(int32 NewStackCount);
	void SetEquipped(bool bInEquipped) { bEquipped = bInEquipped; }
	bool InitializeRuntimeState(const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates);
	void AddInitialRuntimeState(const TInstancedStruct<FTerItemRuntimeState>& State);
	bool RestoreRuntimeState(const TArray<TInstancedStruct<FTerItemRuntimeState>>& SavedState,
		const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates, FString& OutError);

	friend class UTerItemFragment;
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

	UPROPERTY()
	TArray<TInstancedStruct<FTerItemRuntimeState>> RuntimeState;

	// Non-owning, scoped to one synchronous creation hook; never retained after initialization.
	const UTerItemFragment* InitializingFragment = nullptr;
	const TArray<TInstancedStruct<FTerItemRuntimeState>>* InitializingStates = nullptr;
	bool bInitializingRuntimeState = false;
};
