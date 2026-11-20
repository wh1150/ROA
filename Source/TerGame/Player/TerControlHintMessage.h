#pragma once

#include "CoreMinimal.h"
#include "TerControlHintMessage.generated.h"

class APlayerController;

/**
 * Ter.Player.UI.ControlHint: show or hide the non-pausing control hint of one player.
 * Fire and forget; the hint widget sends nothing back.
 */
USTRUCT(BlueprintType)
struct TERGAME_API FTerControlHintMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|ControlHint")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	/** RowName in the hint widget's content table; the row sets the text and how long it stays. None hides the current hint. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|ControlHint")
	FName HintId;
};
