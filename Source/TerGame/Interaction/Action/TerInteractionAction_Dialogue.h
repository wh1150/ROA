#pragma once

#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Dialogue.generated.h"

class UTerDialoguePlaybackPolicy;
class UTerDialogueScriptDataAsset;

/** Starts the configured dialogue for the interacting player and target actor. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Dialogue : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Dialogue();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DialogueAction")
	TSoftObjectPtr<UTerDialogueScriptDataAsset> Script;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DialogueAction")
	TObjectPtr<UTerDialoguePlaybackPolicy> Policy;

private:
	UFUNCTION()
	void HandleDialogueFinished(ETerDialoguePlaybackState State, FText Error);
};
