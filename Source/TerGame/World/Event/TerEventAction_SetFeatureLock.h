#pragma once

#include "GameplayTagContainer.h"
#include "World/Event/TerEventAction.h"
#include "TerEventAction_SetFeatureLock.generated.h"

UCLASS(meta=(DisplayName="Set Feature Lock"))
class TERGAME_API UTerEventAction_SetFeatureLock : public UTerEventAction
{
	GENERATED_BODY()

protected:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feature Access Action")
	bool bLock = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Feature Access Action", meta=(Categories="Ter.Feature"))
	FGameplayTagContainer Features;
};
