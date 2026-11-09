#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialoguePresentationController.h"
#include "Engine/DataAsset.h"
#include "TerDialoguePlaybackPolicy.generated.h"

class UTerDialogueLetterBoxWidget;

UENUM(BlueprintType)
enum class ETerDialogueReceiverLoadPolicy : uint8
{
	OnDemand,
	PreloadBeforePlay
};

/** Session preparation policy. Action resources remain owned by gameplay receivers. */
UCLASS(BlueprintType)
class TERGAME_API UTerDialoguePlaybackPolicy : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	TSoftClassPtr<UTerDialogueLetterBoxWidget> WidgetClass;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	FGameplayTag LayerTag;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	FTerDialoguePresentationOptions PresentationOptions;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	bool bShowUI = true;
	
	/** CinematicOnly sessions suppress gameplay HUD by default; event hosts opt out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	bool bHideHUDDuringSession = true;

	/** Publish local subtitle messages for CinematicOnly Timed Lines; does not create a widget. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	bool bPublishSubtitles = false;
	
	/** Reject by default. Explicit replacement cancels the previous UI session for this player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|UI")
	bool bReplaceExisting = false;
	
	/** Required completion owners registered for the request's target actor (exact tag matching). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Preparation")
	FGameplayTagContainer RequiredActions;
	
	/** Preload calls the receiver interface once per session before any node executes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Preparation")
	ETerDialogueReceiverLoadPolicy ReceiverLoadPolicy = ETerDialogueReceiverLoadPolicy::OnDemand;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Preparation", meta=(ClampMin="0.01"))
	float PreparationTimeoutSeconds = 30.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Skip", meta=(ClampMin="0.01"))
	float SkipAcknowledgementTimeoutSeconds = 2.f;
};
