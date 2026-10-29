#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_StartBossCombat.generated.h"

class ATerEnemySpawner;

UCLASS(meta=(DisplayName="Start Spawner Boss Combat"))
class TERGAME_API UTerEventAction_StartBossCombat : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<ATerEnemySpawner> Spawner;
};
