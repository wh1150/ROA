#pragma once

#include "World/Event/TerEventAction.h"
#include "World/Event/TerEventEquipItem.h"
#include "TerEventAction_EquipItem.generated.h"

UCLASS(meta=(DisplayName="Give Item / Optional Equip"))
class TERGAME_API UTerEventAction_EquipItem : public UTerEventAction
{
	GENERATED_BODY()

public:
	/** Returns the immediate result or async-start acceptance; final async failures are logged. */
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equip Item Action")
	FTerEventEquipItemPayload Equipment;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerEventEquipItemOperation>> PendingOperations;
};
