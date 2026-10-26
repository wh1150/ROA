#pragma once

#include "Combat/TerBurstModifierProvider.h"
#include "Engine/DataTable.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_BurstSlotUpgradeModule.generated.h"

class UTerBurstSlotUpgradeModuleData;

/** Sheet-authored numbers; the module never stores a burst number. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerBurstModifierRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst")
	FName ItemRowName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(ClampMin="0"))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(ClampMin="0"))
	float PoiseDamageMultiplier = 1.0f;

	/** Named arguments: DamageMultiplier, PoiseDamageMultiplier. Values are literal multipliers, not percentages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(MultiLine=true, DataTableImportOptional))
	FText Description;
};

/** Optional numeric and behavior upgrades for the Burst of the equipped numbered cell. */
UCLASS()
class TERGAME_API UTerItemFragment_BurstSlotUpgradeModule : public UTerItemFragment
{
	GENERATED_BODY()

public:
	/** Optional behavior data; at least Module or ModifierRow must be configured. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Burst")
	TObjectPtr<UTerBurstSlotUpgradeModuleData> Module;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Burst", meta=(RowType="/Script/TerGame.TerBurstModifierRow"))
	FDataTableRowHandle ModifierRow;

	const FTerBurstModifierRow* ResolveRow(const UTerItemDefinition& Definition, FString& OutError) const;
	bool GetModifiers(const UTerItemDefinition& Definition, FTerBurstModifiers& OutModifiers, FString& OutError) const;
	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows,
		const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
