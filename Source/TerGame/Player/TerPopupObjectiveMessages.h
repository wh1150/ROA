#pragma once

#include "CoreMinimal.h"
#include "World/Objective/TerObjectiveTypes.h"
#include "TerPopupObjectiveMessages.generated.h"

class APlayerController;

/** Both ACK and Closed must echo this identity, including PlayerController. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupResponseMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FGuid SessionId;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FGuid RequestId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupPresentationMessage : public FTerPopupResponseMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FName PopupId;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	bool bVisible = false;
};

/** Complete objective snapshot. RequestId identifies a publication, not a Dialogue Action. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	/** Invalid for Main; Event is scoped to the publishing session. */
	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FGuid SessionId;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FGuid RequestId;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FName ObjectiveId;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	ETerObjectiveLayer Layer = ETerObjectiveLayer::Main;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	ETerObjectiveState State = ETerObjectiveState::InProgress;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	FText Title;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	TArray<FTerObjectiveSubSnapshot> SubObjectives;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	TArray<FTerObjectiveMarker> Markers;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	bool bVisible = true;

	/** Fade belongs to this group, never to the entire player's HUD. */
	UPROPERTY(BlueprintReadOnly, Category="Objective")
	bool bFadingOut = false;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	float CompletedHoldSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Objective")
	float FadeOutSeconds = 0.f;

	/** Lets widgets created during a fade resume its remaining duration. */
	UPROPERTY(BlueprintReadOnly, Category="Objective")
	double FadeStartedAt = 0.0;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveRequestMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	/** Invalid requests all snapshots for this player. */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	FGuid RequestId;
};
