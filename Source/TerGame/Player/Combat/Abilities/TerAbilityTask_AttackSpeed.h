#pragma once

#include "Abilities/Tasks/AbilityTask.h"
#include "TerAbilityTask_AttackSpeed.generated.h"

class UTerGameplayAbility_Attack;

/** Ticks only while an attack speed blend is running. */
UCLASS()
class TERGAME_API UTerAbilityTask_AttackSpeed : public UAbilityTask
{
	GENERATED_BODY()

public:
	UTerAbilityTask_AttackSpeed();
	static UTerAbilityTask_AttackSpeed* Create(UTerGameplayAbility_Attack* OwningAbility);
	virtual void TickTask(float DeltaTime) override;
};
