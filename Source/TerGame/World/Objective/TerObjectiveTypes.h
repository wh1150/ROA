#pragma once

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TerObjectiveTypes.generated.h"

UENUM(BlueprintType)
enum class ETerObjectiveCountDisplay : uint8
{
	Auto UMETA(DisplayName="Auto", ToolTip="Show the count only when RequiredCount is at least 2."),
	Always UMETA(DisplayName="Always", ToolTip="Always show the count, including one-time objectives."),
	Hidden UMETA(DisplayName="Hidden", ToolTip="Hide the count.")
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Categories="Ter.Player.Event"))
	FGameplayTag EventTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName TargetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 RequiredCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bShowMarker = false;

	/** Optional world marker location ID. If empty, the marker uses TargetId. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bShowMarker"))
	FName MarkerTargetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(MultiLine=true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	ETerObjectiveCountDisplay CountDisplay = ETerObjectiveCountDisplay::Auto;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FName ObjectiveId;

	UPROPERTY(BlueprintReadOnly)
	int32 Count = 0;
};

USTRUCT()
struct TERGAME_API FTerObjectiveSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerObjectiveProgress> Active;

	UPROPERTY()
	TArray<FName> Completed;
};
