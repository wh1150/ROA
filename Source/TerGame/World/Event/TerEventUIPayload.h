#pragma once

#include "CoreMinimal.h"
#include "World/Objective/TerObjectiveSignal.h"
#include "TerEventUIPayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowPopupPayload
{
	GENERATED_BODY()

	/** UI-owned content identifier; may identify training or any other popup content. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Popup Action")
	FName PopupId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventTrackObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FTerObjectiveSignal Signal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action", meta=(ClampMin="1"))
	int32 TargetCount = 1;

	/** Dialogue's payload codec supports FString, not FText. Converted only for presentation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FString DisplayName;

	/**
	 * Optional. Counts into the session objective with this key (ShowObjective) and completes it on reaching TargetCount.
	 * When no such objective exists, one is created with this key and DisplayName. None = own objective entry.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FName ObjectiveKey;
};

/** v1 payload of Ter.Dialogue.Action.Event.Objective.ShowObjective: shows a session objective and completes immediately. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowObjectivePayload
{
	GENERATED_BODY()

	/** Session-unique key used by CompleteObjective and TrackObjective. Showing an existing key replaces its text and reopens it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FName ObjectiveKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FString DisplayName;
};

/** v1 payload of Ter.Dialogue.Action.Event.Objective.CompleteObjective. Fails when the key is not shown in this session. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventCompleteObjectivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Action")
	FName ObjectiveKey;
};
