#pragma once

#include "Abilities/Tasks/AbilityTask.h"
#include "TerAbilityTask_RideAimTick.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerRideAimTicked);

/**
 * 탑승 조종용 매 프레임 틱. 카메라(컨트롤 회전)를 프레임마다 드론의 방향에 맞춰야 하므로
 * 고정 주기 타이머가 아니라 태스크 틱을 쓴다. 어빌리티가 끝나면 태스크도 함께 끝난다.
 */
UCLASS()
class TERGAME_API UTerAbilityTask_RideAimTick : public UAbilityTask
{
	GENERATED_BODY()

public:
	UTerAbilityTask_RideAimTick();
	static UTerAbilityTask_RideAimTick* Create(UGameplayAbility* OwningAbility);

	virtual void Activate() override {}
	virtual void TickTask(float DeltaTime) override;

	UPROPERTY(BlueprintAssignable)
	FTerRideAimTicked Ticked;
};
