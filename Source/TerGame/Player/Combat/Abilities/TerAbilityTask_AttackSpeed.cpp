#include "TerAbilityTask_AttackSpeed.h"

#include "TerGameplayAbility_Attack.h"

UTerAbilityTask_AttackSpeed::UTerAbilityTask_AttackSpeed()
{
	bTickingTask = true;
}

UTerAbilityTask_AttackSpeed* UTerAbilityTask_AttackSpeed::Create(UTerGameplayAbility_Attack* OwningAbility)
{
	return NewAbilityTask<UTerAbilityTask_AttackSpeed>(OwningAbility);
}

void UTerAbilityTask_AttackSpeed::TickTask(const float DeltaTime)
{
	Super::TickTask(DeltaTime);
	UTerGameplayAbility_Attack* Attack = Cast<UTerGameplayAbility_Attack>(Ability);
	if (!Attack || !Attack->UpdateAttackSpeed(DeltaTime))
	{
		EndTask();
	}
}
