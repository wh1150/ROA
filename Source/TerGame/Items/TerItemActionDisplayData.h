#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerItemActionDisplayData.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemActionDisplayEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Action")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item|Action")
	int32 SortOrder = 0;
};

/** Referenced by the future UI/VM composition point; never required for gameplay execution. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerItemActionDisplayData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Action", meta=(ForceInlineRow, Categories="Ter.Item.Action"))
	TMap<FGameplayTag, FTerItemActionDisplayEntry> Actions;

	UFUNCTION(BlueprintPure, Category="Item|Action")
	FTerItemActionDisplayEntry GetActionDisplay(FGameplayTag ActionTag) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
