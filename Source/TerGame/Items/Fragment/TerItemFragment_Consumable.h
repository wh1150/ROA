#pragma once

#include "Engine/DataTable.h"
#include "Items/TerConsumableEffectRegistry.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_Consumable.generated.h"

class FDataValidationContext;
class UAnimMontage;
class UTerItemDefinition;

/** Resolved static data, not a pre-applied GameplayEffect or an item runtime state. */
struct FTerResolvedConsumableEffect
{
	TSubclassOf<UGameplayEffect> EffectClass;
	FGameplayTag SetByCallerTag;
	float Magnitude = 0.0f;
};

/** Explicitly selected table rows are applied in this array's order. */
UCLASS()
class TERGAME_API UTerItemFragment_Consumable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	/** Each handle provides a table reference and the editor's row picker. No table scan. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effects", meta=(RowType="/Script/TerGame.TerConsumableEffectRow"))
	TArray<FDataTableRowHandle> EffectRows;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effects")
	TObjectPtr<UTerConsumableEffectRegistry> EffectRegistry;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Animation")
	TObjectPtr<UAnimMontage> UseMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable", meta=(ClampMin="1", UIMin="1"))
	int32 ConsumeCount = 1;

	/** Resolves selected rows and checks the registry and all required SetByCaller inputs. */
	bool ResolveEffects(const UTerItemDefinition& Definition, TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
