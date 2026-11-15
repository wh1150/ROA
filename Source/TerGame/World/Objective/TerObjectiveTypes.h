#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "World/Objective/TerObjectiveSignal.h"
#include "TerObjectiveTypes.generated.h"

class USceneComponent;

UENUM(BlueprintType)
enum class ETerObjectiveLayer : uint8
{
	Main,
	Event
};

UENUM(BlueprintType)
enum class ETerObjectiveState : uint8
{
	InProgress,
	Satisfied,
	Completed
};

/** Conditions belong to content, rather than to the Dialogue that publishes it. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveSubDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FName Key;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FText Text;

	/** Zero hides the count; a conditional text-only objective needs one signal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective", meta=(ClampMin="0"))
	int32 TargetCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	bool bHasCondition = false;

	/** R3 can extend this signal description and its observer without changing Action payloads. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective", meta=(EditCondition="bHasCondition"))
	FTerObjectiveSignal Condition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	bool bShowMarker = false;

	/** Shared by target-based conditions and the optional world marker. Multiple actors may share an ID. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FName TargetId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveMarker
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FGuid RequestId;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FName SubObjectiveKey;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FName TargetId;

	/** Weak reference lets the UI follow moving targets without retaining streamed level actors. */
	UPROPERTY(BlueprintReadOnly, Category="Objective")
	TWeakObjectPtr<USceneComponent> Target;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FVector WorldLocation = FVector::ZeroVector;
};

/** RowName is the stable ObjectiveId used by Actions and saves. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	TArray<FTerObjectiveSubDefinition> SubObjectives;

	bool Validate(FString& OutError) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveSubSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FName Key;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FText Text;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	int32 CurrentCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	int32 TargetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	bool bSatisfied = false;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	bool bShowMarker = false;
};

USTRUCT()
struct FTerObjectiveSubSave
{
	GENERATED_BODY()

	UPROPERTY()
	FName Key;

	UPROPERTY()
	int32 CurrentCount = 0;

	UPROPERTY()
	bool bSatisfied = false;
};

USTRUCT()
struct FTerObjectiveSaveEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FName ObjectiveId;

	UPROPERTY()
	TArray<FTerObjectiveSubSave> SubObjectives;
};

USTRUCT()
struct FTerObjectiveSaveData
{
	GENERATED_BODY()

	/** At most one active main objective. Completed entries are stored separately. */
	UPROPERTY()
	TArray<FTerObjectiveSaveEntry> Active;

	UPROPERTY()
	TArray<FName> Completed;
};
