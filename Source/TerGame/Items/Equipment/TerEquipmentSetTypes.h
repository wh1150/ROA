#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerEquipmentSetTypes.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentSetStageSummary
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadOnly)
	int32 RequiredCount = 0;
	
	UPROPERTY(BlueprintReadOnly)
	bool bEligible = false;
	
	UPROPERTY(BlueprintReadOnly)
	bool bActive = false;
	
	UPROPERTY(BlueprintReadOnly)
	TArray<FText> EffectDescriptions;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentSetSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FGameplayTag SetTag;

	UPROPERTY(BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly)
	int32 EquippedCount = 0;

	UPROPERTY(BlueprintReadOnly)
	TArray<FTerEquipmentSetStageSummary> Stages;
};
