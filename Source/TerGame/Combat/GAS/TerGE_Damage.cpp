#include "Combat/GAS/TerGE_Damage.h"

#include "Combat/GAS/TerExecCalc_Damage.h"

UTerGE_Damage::UTerGE_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition& Execution = Executions.AddDefaulted_GetRef();
	Execution.CalculationClass = UTerExecCalc_Damage::StaticClass();
}
