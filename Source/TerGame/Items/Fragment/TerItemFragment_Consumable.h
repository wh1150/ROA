#pragma once

#include "Engine/DataTable.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "TerItemFragment_Consumable.generated.h"

class FDataValidationContext;
class UAnimMontage;
class UTerItemDefinition;

/** Explicitly selected table rows are applied in this array's order. */
UCLASS()
class TERGAME_API UTerItemFragment_Consumable : public UTerItemFragment_Usable
{
	GENERATED_BODY()

public:
	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

	/** Each handle provides a table reference and the editor's row picker. No table scan. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effects", meta=(RowType="/Script/TerGame.TerConsumableEffectRow"))
	TArray<FDataTableRowHandle> EffectRows;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable", meta=(ClampMin="1", UIMin="1"))
	int32 ConsumeCount = 1;

	/** Resolves selected rows and checks the registry and all required SetByCaller inputs. */
	bool ResolveEffects(const UTerItemDefinition& Definition, TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const;
	virtual bool ResolveUse(const UTerItemInstance& Instance, TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const override;
	virtual bool CanUse(const UTerItemInstance& Instance, FString& OutError) const override;
	virtual bool PayUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const override;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
