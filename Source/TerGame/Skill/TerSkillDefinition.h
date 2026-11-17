#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerSkillDefinition.generated.h"

class UGameplayEffect;
class UTexture2D;

/** One learnable skill. Usually generated from the skill sheet by UTerSkillSheetParser. */
UCLASS(BlueprintType)
class TERGAME_API UTerSkillDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill", meta=(Categories="Ter.Skill"))
	FGameplayTag SkillTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	FText DisplayName;

	/** {0}, {1}, ... are replaced by ParameterValues in order. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill", meta=(MultiLine=true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill", meta=(ClampMin="0"))
	int32 Price = 0;

	/** Granted for free at game start, and kept after loading a save or resetting skills. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	bool bLearnedByDefault = false;

	/** 시트의 Icon 경로를 저장하며, UI에서 표시할 때 비동기로 불러온다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	TSoftObjectPtr<UTexture2D> Icon;

	/** Empty while the skill is not implemented; such a skill can be shown but not learned. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	TSubclassOf<UGameplayEffect> EffectClass;

	/** Values for the effect's ParameterOrder, in the same order. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	TArray<float> ParameterValues;

	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	FText GetFormattedDescription() const;

	/** Checks that a description only uses {0}..{NumValues - 1}. */
	static bool ValidateDescription(const FText& InDescription, int32 NumValues, FString& OutError);

	/** Validates that the skill can be learned: tag, price, a concrete Infinite GE, and one value per GE parameter. */
	bool ValidateDefinition(FString& OutError) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
