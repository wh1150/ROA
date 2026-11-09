#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_StartEvent.generated.h"

class AActor;

UCLASS(meta=(DisplayName="Start Event Host"))
class TERGAME_API UTerEventAction_StartEvent : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	/** Leave empty to start the Event Host component on this trigger. Set only to start another actor's Event Host. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Event Action")
	TObjectPtr<AActor> EventHost;
};
