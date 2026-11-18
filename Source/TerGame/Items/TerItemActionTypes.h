#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentSetTypes.h"
#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "TerItemActionTypes.generated.h"

/** Presentation values supplied by the caller; Items never resolves PlayerState ownership. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerItemInfoContext
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item|Info")
	TMap<FGameplayTag, FText> SlotDisplayNames;

	UPROPERTY(BlueprintReadWrite, Category="Item|Info")
	TArray<FTerEquipmentSetSummary> EquipmentSets;

	/** Presentation snapshot supplied by EquipmentManager; keyed by inventory instance identity. */
	UPROPERTY()
	TMap<FGuid, FTerEquipmentEffectSource> EquippedEffectSources;

	FText GetSlotDisplayName(FGameplayTag SlotType) const;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemActionContext
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item|Action")
	bool bIsShop = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemAction
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Item|Action")
	FGameplayTag ActionTag;

	UPROPERTY(BlueprintReadOnly, Category="Item|Action")
	bool bEnabled = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemInfoRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	FGameplayTag KeyTag;

	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	FText Value;

	/** When present, replaces the label/value presentation. */
	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	FText Description;

	/** Retains description-only presentation even if all format arguments are empty. */
	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	bool bUseDescription = false;

	// --- 상시 GAS 속성 수정 효과인지 표시용 데이터에 명시한다. -----------------------------
	UPROPERTY(BlueprintReadOnly, Category="Item|Info")
	bool bIsAttributeEffect = false;
};
