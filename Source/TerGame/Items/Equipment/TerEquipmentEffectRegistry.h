#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerEquipmentEffectRegistry.generated.h"

class UGameplayEffect;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectRegistration
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> EffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	FGameplayTag SetByCallerTag;
};

/** Fragment-scoped vocabulary. Tags and attributes may be supplied by content plugins. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerEquipmentEffectRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effects", meta=(ForceInlineRow))
	TMap<FGameplayTag, FTerEquipmentEffectRegistration> Effects;

	const FTerEquipmentEffectRegistration* ResolveEffect(FGameplayTag EffectTag, FString& OutError) const;
	FText GetEffectDisplayName(FGameplayTag EffectTag) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
