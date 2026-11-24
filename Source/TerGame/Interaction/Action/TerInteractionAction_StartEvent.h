#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_StartEvent.generated.h"

class UTerEventHostComponent;

UCLASS(meta=(DisplayName="Start Event Host"))
class TERGAME_API UTerInteractionAction_StartEvent : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_StartEvent();
	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

protected:
	/** Leave empty to start the Event Host component on the interaction target. Set only to start another actor's Event Host. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="StartEventAction")
	TObjectPtr<AActor> EventHost;

private:
	UTerEventHostComponent* ResolveHost(const AActor* Target) const;
};
