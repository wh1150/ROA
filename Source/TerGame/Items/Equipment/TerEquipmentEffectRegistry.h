#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerEquipmentEffectRegistry.generated.h"

class UGameplayEffect;

UENUM(BlueprintType)
enum class ETerEquipmentValueFormat : uint8
{
	Default,
	Integer,
	Decimal,
	Percent
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectRegistration
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> EffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(Categories="Ter.Item.Data.Equipment"))
	FGameplayTag SetByCallerTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Display")
	ETerEquipmentValueFormat ValueFormat = ETerEquipmentValueFormat::Default;

	/** Fixed fractional digits for Decimal/Percent. Percent uses ratios: 0.2 = 20%. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Display", meta=(ClampMin="0", ClampMax="9"))
	int32 FractionalDigits = 0;

	FText FormatValue(float Value) const;
};

/** Fragment-scoped vocabulary. Tags and attributes may be supplied by content plugins. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerEquipmentEffectRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effects", meta=(ForceInlineRow, Categories="Ter.Item.Effect"))
	TMap<FGameplayTag, FTerEquipmentEffectRegistration> Effects;

	/** Exact authored event tag (including parent subscription tags) to localized name. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effects", meta=(ForceInlineRow, Categories="Ter.Player.Event"))
	TMap<FGameplayTag, FText> EventDisplayNames;

	FText GetEffectDisplayName(FGameplayTag EffectTag) const;

#if WITH_EDITOR
	void CollectRegistrationErrors(FGameplayTag EffectTag, const FString& Path, TArray<FString>& Errors) const;
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
