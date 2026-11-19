#pragma once

#include "Combat/TerBurstModifierProvider.h"
#include "Containers/ArrayView.h"
#include "Engine/DataTable.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_BurstSlotUpgradeModule.generated.h"

class UTerBurstSlotUpgradeModuleData;

/** Sheet-authored numbers; the module never stores a burst number. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerBurstModifierRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Case-sensitive names shared by runtime formatting and sheet import validation. */
	static TConstArrayView<FString> GetDescriptionArgumentNames();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(ClampMin="0"))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(ClampMin="0"))
	float PoiseDamageMultiplier = 1.0f;

	/** Named arguments: DamageMultiplier, PoiseDamageMultiplier. Values are literal multipliers, not percentages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst", meta=(MultiLine=true, DataTableImportOptional, SheetOptional))
	FText Description;
};

/** Optional numeric and behavior upgrades for every Burst while equipped in a BurstModule cell. */
UCLASS()
class TERGAME_API UTerItemFragment_BurstSlotUpgradeModule : public UTerItemFragment
{
	GENERATED_BODY()

public:
	/** Optional behavior data; at least Module or BurstModifierTable must be configured. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Burst")
	TObjectPtr<UTerBurstSlotUpgradeModuleData> Module;

	/** Optional modifier table keyed by the owning ItemDefinition common RowName; absent means no modifiers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Burst|Data", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerBurstModifierRow"))
	TObjectPtr<UDataTable> BurstModifierTable;

	const FTerBurstModifierRow* ResolveRow(const UTerItemDefinition& Definition, FString& OutError) const;
	bool GetModifiers(const UTerItemDefinition& Definition, FTerBurstModifiers& OutModifiers, FString& OutError) const;
	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows,
		const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
