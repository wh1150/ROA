#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_StartEvent.generated.h"

class ATerEventHost;

UCLASS(meta=(DisplayName="Start Event Host"))
class TERGAME_API UTerEventAction_StartEvent : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Event Action")
	TObjectPtr<ATerEventHost> EventHost;
};
