// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "Items/TerItemGrade.h"
#include "Templates/SubclassOf.h"
#include "Items/TerItemRuntimeState.h"
#include "TerItemDefinition.generated.h"

class UTerItemFragment;
struct FTerItemCommonRow;

UCLASS(BlueprintType, Const, NotBlueprintable)
class TERGAME_API UTerItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item", meta=(Categories="Ter.Item.Category"))
	FGameplayTag ItemCategory;

	/** Row in the item common table. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Data", meta=(RowType="/Script/TerGame.TerItemCommonRow"))
	FDataTableRowHandle CommonDataRow;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Instanced, Category="Item")
	TArray<TObjectPtr<UTerItemFragment>> Fragments;

	/** Returns the selected item common DataTable row name. */
	UFUNCTION(BlueprintPure, Category="Item")
	FName GetRowName() const { return CommonDataRow.RowName; }

	/** Returns the common table row, or nullptr when the row is missing. */
	const FTerItemCommonRow* GetCommonData() const;

	/** Returns 1 for stateful items or missing rows; otherwise the table MaxStackCount. */
	UFUNCTION(BlueprintPure, Category="Item")
	int32 GetMaxStackCount() const;

	UFUNCTION(BlueprintPure, Category="Item")
	int32 GetPrice() const;

	UFUNCTION(BlueprintPure, Category="Item")
	bool IsSellable() const;

	UFUNCTION(BlueprintPure, Category="Item")
	bool IsRemovalBlocked() const;

	bool HasRuntimeState() const;
	bool ValidateRuntimeStateDeclarations(FString& OutError) const;

	UFUNCTION(BlueprintPure, Category="Item")
	FText GetDisplayName() const;

	UFUNCTION(BlueprintPure, Category="Item")
	FText GetDescription() const;

	UFUNCTION(BlueprintPure, Category="Item")
	ETerItemGrade GetGrade() const;

	UFUNCTION(BlueprintPure, Category="Item", meta=(DeterminesOutputType="FragmentClass"))
	const UTerItemFragment* FindFragmentByClass(TSubclassOf<UTerItemFragment> FragmentClass) const;

	template <typename FragmentType>
	const FragmentType* FindFragment() const
	{
		return Cast<FragmentType>(FindFragmentByClass(FragmentType::StaticClass()));
	}

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
#if WITH_EDITORONLY_DATA
	virtual void UpdateAssetBundleData() override;
#endif

private:
	friend class UTerItemInstance;
	friend class UTerInventoryManagerComponent;
	void CollectInitialRuntimeStates(TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& OutStates) const;
	int32 GetMaxStackCount(const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates) const;
	bool ValidateRuntimeStateDeclarations(const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates,
		FString& OutError) const;
};
