#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_Spawn.generated.h"

class ATerEnemySpawner;

/** Requests spawning immediately; does not wait for asynchronous preparation or defeat. */
UCLASS(meta=(DisplayName="Spawn Enemies"))
class TERGAME_API UTerEventAction_Spawn : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Action")
	TArray<TObjectPtr<ATerEnemySpawner>> Spawners;
};
