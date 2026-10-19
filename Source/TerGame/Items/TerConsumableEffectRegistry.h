#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "TerConsumableEffectRegistry.generated.h"

class UGameplayEffect;

USTRUCT(BlueprintType)
struct TERGAME_API FTerConsumableEffectRegistration
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> EffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(Categories="Ter.Item.Data"))
	FGameplayTag SetByCallerTag;
};

/** Shared effect vocabulary. A Consumable Fragment can use only its referenced registry. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerConsumableEffectRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effects", meta=(ForceInlineRow, Categories="Ter.Item.Effect"))
	TMap<FGameplayTag, FTerConsumableEffectRegistration> Effects;

	const FTerConsumableEffectRegistration* ResolveEffect(FGameplayTag EffectTag, FString& OutError) const;
	FText GetEffectDisplayName(FGameplayTag EffectTag) const;

	static void GatherRequiredSetByCallerTags(const UGameplayEffect& Effect,
		FGameplayTagContainer& OutRequiredTags, bool& bOutUsesNameBasedSetByCaller);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
