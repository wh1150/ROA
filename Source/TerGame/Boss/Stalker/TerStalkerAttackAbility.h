#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerStalkerAttackAbility.generated.h"

class UAbilityTask_ApplyRootMotionConstantForce;

// 거리 조절 이동 방식. 스토커는 점프 대신 땅에 붙어 움직인다.
UENUM(BlueprintType)
enum class EStalkerRepositionMove : uint8
{
	// 걸음: 타겟을 바라본 채 뒤/앞/옆으로 걷는다. 목표 거리에 닿으면 바로 멈춘다.
	Walk,
	// 낮고 빠른 이동: 정해진 시간 동안 일정 속도로 미끄러지듯 이동한다.
	Dash
};

USTRUCT(BlueprintType)
struct TERGAME_API FStalkerRepositionOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EStalkerRepositionMove Move = EStalkerRepositionMove::Walk;

	// 타겟이 이 거리 안에 있을 때 쓴다(배열 순서대로 처음 맞는 하나).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float MinTargetDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float MaxTargetDistance = 500.0f;

	// 이 거리가 될 때까지 움직인다. 지금보다 멀면 물러나고 가까우면 다가간다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float TargetDistance = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1", Units="cm/s"))
	float Speed = 350.0f;

	// 0이면 곧장 뒤/앞, 1이면 완전히 옆으로. 옆 방향은 바닥이 비어 있는 쪽을 고른다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1"))
	float StrafeRatio = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="s"))
	float MaxDuration = 1.5f;

	// 이동 중 몸통 동작. 루트 모션이 없으면 GA가 Speed로 밀고 다리는 절차적 보행이 디딘다.
	// 루트 모션이 있으면 애니메이션이 직접 옮기며(Speed/StrafeRatio/MaxDuration 무시), 몽타주가 끝날 때 공격으로 넘어간다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimMontage> Montage;
};

// 스토커 공격 Ability 공통 기반 (user, 2026-11-17: 공용 GA는 건드리지 않고 스토커 전용으로).
// 패턴이 골라졌는데 타겟 거리가 RepositionOptions의 범위에 들면, 본 공격 전에 먼저 걷거나 낮게 빠르게 이동해
// 거리를 맞춘 뒤 원래 공격 흐름(UBossAttackAbility)을 시작한다. 옵션이 비어 있으면 동작은 이전과 같다.
// 가까운 거리에서도 골라지게 하려면 DA의 하드 범위도 그 거리까지 넓혀야 한다(셀렉터는 공용 범위 검사만 한다).
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerAttackAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition")
	TArray<FStalkerRepositionOption> RepositionOptions;

	// 이동하는 동안 타겟을 향해 도는 속도(deg/s).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0"))
	float RepositionTurnSpeed = 240.0f;

	// 목표 거리와 이만큼 차이 나면 이미 맞은 것으로 본다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0", Units="cm"))
	float RepositionTolerance = 60.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0", Units="s"))
	float RepositionMontageBlendOut = 0.2f;

	// 루트 모션 몽타주로 이동할 때 필요한 거리에 맞춰 늘이거나 줄이는 배율 한계(최소, 최대).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition")
	FVector2D RepositionRootMotionScaleRange = FVector2D(0.7f, 1.3f);

	bool IsRepositioning() const { return bRepositioning; }

private:
	bool TryStartReposition(const FGameplayAbilityActorInfo* ActorInfo);
	// 다음 틱마다 다시 예약된다. 파생 GA들이 UpdateWindupApproach를 각자 덮어쓰므로 그 경로에 끼지 않는다.
	void TickReposition(int32 Serial);
	void StopRepositionMovement();
	void FinishReposition();

	bool bRepositioning = false;
	bool bResumingAttack = false;
	int32 RepositionSerial = 0;
	float RepositionElapsed = 0.0f;
	float RepositionDuration = 0.0f;
	float RepositionGoal = 0.0f;
	// 목표 거리 쪽으로 움직이는 성분이 있을 때만 거리 도달로 끝낸다(완전 옆걸음은 시간으로 끝난다).
	bool bRepositionRadial = true;
	bool bRootMotionReposition = false;
	float SavedRootMotionScale = 1.0f;
	bool bMovingAway = true;
	bool bSavedOrientToMovement = false;
	bool bSavedControllerDesiredRotation = false;
	bool bSavedControllerYaw = false;

	FGameplayAbilitySpecHandle SavedHandle;
	const FGameplayAbilityActorInfo* SavedActorInfo = nullptr;
	FGameplayAbilityActivationInfo SavedActivationInfo;
	FGameplayEventData SavedTrigger;
	bool bHasSavedTrigger = false;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> RepositionTask;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> RepositionMontage;
};
