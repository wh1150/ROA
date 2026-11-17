#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerMachineGunAbility.generated.h"

// 스토커 기관총 패턴 공용 GA(MachineGun, GunSweep). MachineGun: 몸은 게처럼 옆으로 미끄러지고 포탑만 플레이어를 노린다. 사격은 몽타주의 Boss Gun Fire 구간,
// 옆걸음은 Movement 구간(MovementSpeed)이 맡는다. 옆걸음 방향은 활성화마다 좌우 무작위.
// 탄 피해/경직은 패턴 시트(Damage/PoiseDamage) 값을 발당 값으로 쓴다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerMachineGunAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 몽타주의 Sweep 사격 각도를 활성화마다 50% 확률로 좌우 반전한다(쓸기 시작 쪽이 매번 달라진다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Gun")
	bool bRandomSweepSide = true;

	// Stitch(박음질) 사격 중 포탑이 몸 기준으로 돌 수 있는 최대 속도. 낮을수록 옆으로 뛰어 탄착선을 따돌리기 쉽다. 0이면 제한 없음.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Gun", meta=(ClampMin="0", Units="deg"))
	float StitchTurnSpeed = 18.0f;
};
