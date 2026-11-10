#include "Player/Abilities/TerAbilityTask_RideAimTick.h"

UTerAbilityTask_RideAimTick::UTerAbilityTask_RideAimTick()
{
	bTickingTask = true;
}

UTerAbilityTask_RideAimTick* UTerAbilityTask_RideAimTick::Create(UGameplayAbility* OwningAbility)
{
	return NewAbilityTask<UTerAbilityTask_RideAimTick>(OwningAbility);
}

void UTerAbilityTask_RideAimTick::TickTask(const float DeltaTime)
{
	Super::TickTask(DeltaTime);
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		Ticked.Broadcast();
	}
}
