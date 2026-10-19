#pragma once

#include "Items/TerConsumableEffectRegistry.h"
#include "Items/TerItemFragment.h"
#include "TerItemFragment_Usable.generated.h"

class UAnimMontage;
class UTerInventoryManagerComponent;

/** Resolved static data, not a pre-applied GameplayEffect or an item runtime state. */
struct FTerResolvedConsumableEffect
{
	FGameplayTag EffectTag;
	TSubclassOf<UGameplayEffect> EffectClass;
	FGameplayTag SetByCallerTag;
	float Magnitude = 0.0f;
};

/** Item-specific use data and costs; the ability owns activation and effect application. */
UCLASS(Abstract)
class TERGAME_API UTerItemFragment_Usable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	virtual void GetProvidedActions(FGameplayTagContainer& OutActions) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Use")
	TObjectPtr<UAnimMontage> UseMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Use")
	TObjectPtr<UTerConsumableEffectRegistry> EffectRegistry;

	virtual bool ResolveUse(const UTerItemInstance& Instance, TArray<FTerResolvedConsumableEffect>& OutEffects,
		FString& OutError) const PURE_VIRTUAL(UTerItemFragment_Usable::ResolveUse, return false;);
	/** Checks the item's cost without mutating it or requiring ability activation. */
	virtual bool CanUse(const UTerItemInstance& Instance, FString& OutError) const PURE_VIRTUAL(UTerItemFragment_Usable::CanUse, return false;);
	virtual bool PayUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const
		PURE_VIRTUAL(UTerItemFragment_Usable::PayUseCost, return false;);
};
