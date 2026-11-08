#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_StartEvent.generated.h"

class ATerEventHost;

UCLASS(meta=(DisplayName="Start Event Host"))
class TERGAME_API UTerInteractionAction_StartEvent : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_StartEvent();
	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual void Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

protected:
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="StartEventAction")
	TObjectPtr<ATerEventHost> EventHost;
};
