#pragma once

#include "World/Event/TerEventAction.h"
#include "World/Event/TerEventEquipItem.h"
#include "TerEventAction_EquipItem.generated.h"

UCLASS(meta=(DisplayName="Equip Owned Item"))
class TERGAME_API UTerEventAction_EquipItem : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equip Item Action")
	FTerEventEquipItemPayload Equipment;
};
