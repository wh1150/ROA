#pragma once

#include "CoreMinimal.h"
#include "Boss/Stalker/TerStalkerLegSweepAbility.h"
#include "StalkerPlantPullAbility.generated.h"

// 구운 디딤발과 루트 이동을 유지하면서, 박기 전 추적 구간에서만 다음 끌어오기의 거리를 정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerPlantPullAbility : public UStalkerLegSweepAbility
{
	GENERATED_BODY()

public:
	UStalkerPlantPullAbility();
	virtual void UpdateWindupApproach(float DeltaSeconds) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	bool bPullRootScaleSaved = false;
	float PreviousPullRootScale = 1.0f;
};
