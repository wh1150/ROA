#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_SetActive.generated.h"

class AActor;

UCLASS(meta=(DisplayName="Set Event Active"))
class TERGAME_API UTerEventAction_SetActive : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	TArray<TObjectPtr<AActor>> Targets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	bool bActive = true;
};
