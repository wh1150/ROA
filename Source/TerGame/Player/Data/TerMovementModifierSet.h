#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerMovementModifierSet.generated.h"

class UAbilitySystemComponent;

USTRUCT(BlueprintType)
struct TERGAME_API FTerMovementSpeedRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Movement", meta=(Categories="Ter.Player.State,Ter.Combat.State"))
	FGameplayTag RequiredTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Movement", meta=(ClampMin="0.01", ClampMax="1.0", UIMin="0.01", UIMax="1.0"))
	float SpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Movement")
	bool bBlockMovementInput = false;
};

/** Tag-driven movement rules. Matching rules use the lowest speed multiplier and any input block wins. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerMovementModifierSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Movement", meta=(TitleProperty="RequiredTag"))
	TArray<FTerMovementSpeedRule> SpeedRules;

	float CalculateSpeedMultiplier(const UAbilitySystemComponent* AbilitySystem) const;
	bool ShouldBlockMovementInput(const UAbilitySystemComponent* AbilitySystem) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
