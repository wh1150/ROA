#pragma once

#include "GameplayEffectExecutionCalculation.h"
#include "TerExecCalc_Damage.generated.h"

/** Calculates pre-defense incoming damage from authored base damage and optional source AttackPower scaling. */
UCLASS()
class TERGAME_API UTerExecCalc_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UTerExecCalc_Damage();

	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
