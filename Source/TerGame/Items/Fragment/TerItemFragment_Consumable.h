#pragma once

#include "GameplayTagContainer.h"
#include "Items/TerItemFragment.h"
#include "Templates/SubclassOf.h"
#include "TerItemFragment_Consumable.generated.h"

class FDataValidationContext;
class UAnimMontage;
class UGameplayEffect;
class UTerItemDefinition;

USTRUCT(BlueprintType)
struct TERGAME_API FTerConsumableEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effect")
	TSubclassOf<UGameplayEffect> EffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effect", meta=(Categories="Ter.Item.Data"))
	TMap<FGameplayTag, float> SetByCallerMagnitudes;

	static void GatherRequiredSetByCallerTags(const UGameplayEffect& Effect,
		FGameplayTagContainer& OutRequiredTags, bool& bOutUsesNameBasedSetByCaller);
};

/** Ordered gameplay effects, optional use motion, and exact stack cost for a consumable item. */
UCLASS()
class TERGAME_API UTerItemFragment_Consumable : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Effects", meta=(TitleProperty="EffectClass"))
	TArray<FTerConsumableEffectEntry> Effects;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable|Animation")
	TObjectPtr<UAnimMontage> UseMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Consumable", meta=(ClampMin="1", UIMin="1"))
	int32 ConsumeCount = 1;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
