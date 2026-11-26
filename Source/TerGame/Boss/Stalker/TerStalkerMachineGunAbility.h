#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerMachineGunAbility.generated.h"

// 스토커 기관총 패턴 공용 GA(MachineGun, GunSweep). MachineGun: 몸은 게처럼 옆으로 미끄러지고 포탑만 플레이어를 노린다. 사격은 몽타주의 Boss Gun Fire 구간,
// 옆걸음은 Movement 구간(MovementSpeed)이 맡는다. 옆걸음 방향은 활성화마다 좌우 무작위.
// bStrafeWhileFiring이면(user 2026-11-25) Movement 구간 동안 몸통이 항상 플레이어를 바라보고, StrafePickInterval마다
// 좌우를 번갈아 고르며 StrafeDistanceRange 밖이면 앞/뒤 대각선으로 거리를 맞춘다. 이때 MovementSpeed는 0으로 둔다.
// 탄 피해/경직은 패턴 시트(Damage/PoiseDamage) 값을 발당 값으로 쓴다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerMachineGunAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	// 공격 중 이동(UStalkerAttackAbility)을 쓰지 않는다. MachineGun/RetreatFire: 옆걸음·후퇴 이동을 자체로 한다.
	virtual bool AllowsAttackMove() const override { return false; }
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

	// Movement 구간에서 플레이어를 바라보며 이리저리 움직인다(MovementSpeed 대신).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe")
	bool bStrafeWhileFiring = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(ClampMin="0", Units="cm/s", EditCondition="bStrafeWhileFiring"))
	float StrafeSpeed = 300.0f;

	// 방향을 다시 고르는 간격(최소, 최대 초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(EditCondition="bStrafeWhileFiring"))
	FVector2D StrafePickInterval = FVector2D(1.0f, 1.5f);

	// 이 거리 밖이면 앞/뒤 대각선으로 거리를 맞춘다(안이면 옆으로만).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(EditCondition="bStrafeWhileFiring"))
	FVector2D StrafeDistanceRange = FVector2D(700.0f, 1100.0f);

	// 거리 맞출 때 앞/뒤 성분의 비율(0 옆으로만, 1 곧장 앞/뒤).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(ClampMin="0", ClampMax="1", EditCondition="bStrafeWhileFiring"))
	float StrafeRadialWeight = 0.6f;

	// 0에서 StrafeSpeed까지 걸리는 시간. 방향을 뒤집으면 감속 후 재가속해서 무게감이 난다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(ClampMin="0.01", Units="s", EditCondition="bStrafeWhileFiring"))
	float StrafeAccelTime = 0.25f;

	// 몸통이 플레이어를 향해 도는 속도.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Strafe", meta=(ClampMin="0", Units="deg/s", EditCondition="bStrafeWhileFiring"))
	float StrafeFaceTurnSpeed = 120.0f;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	void StartStrafe();
	void StopStrafe();
	void PickStrafeDirection(const class ABossBaseCharacter* Boss, const AActor* Target);
	// 다음 틱마다 다시 예약된다(AI 패턴 틱에 기대지 않는다. 리포지션 이동과 같은 방식).
	void TickStrafe(int32 Serial);

	bool bStrafing = false;
	int32 StrafeSerial = 0;
	uint16 StrafeRootMotionID = 0;
	FVector StrafeVelocity = FVector::ZeroVector;
	FVector StrafeDirection = FVector::ZeroVector;
	float StrafePickTimer = 0.0f;
	float LastStrafeSide = 0.0f;
	bool bStrafeSavedOrient = false;
	bool bStrafeSavedDesiredRotation = false;
	bool bStrafeSavedControllerYaw = false;
};
