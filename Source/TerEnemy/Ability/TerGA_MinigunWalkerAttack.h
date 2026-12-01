#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_MinigunWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class ATerCharacter;
class ATerMinigunWalkerCharacter;

UENUM()
enum class ETerMinigunAttackPhase : uint8
{
	SpinUp,     // 총을 든 채 총열 예열. 조준 AO 가 플레이어를 따라가고, 플레이어가 정면 밖이면 하체 Turn 으로 먼저 돈다(한 번)
	Firing,     // 사격(FireDuration). 조준 AO 가 총구가 가리키던 곳에서 플레이어로 서서히 돈 뒤 따라간다
};

/**
 * Minigun Walker 사격 한 번(총을 든 상태에서 예열 → FireDuration 동안 연사 → 멈춤). 총은 내리지 않는다(캐릭터가 인식 동안 들고 있음).
 * 끝나는 이유를 StateTree 이벤트로 보낸다:
 *  - 사격 시간 끝: Enemy_MinigunHeatVent → 옆으로 이동 후 다시 사격
 *  - 가려진 채 LoseTargetDelay: Enemy_TargetLost
 * 약한 경직은 사격을 멈춘 채 유지했다가 재개하고, 그 밖의 반응은 GA 를 끝낸다.
 */
UCLASS()
class TERENEMY_API UTerGA_MinigunWalkerAttack : public UTerGameplayAbility {
	GENERATED_BODY()

public:
	UTerGA_MinigunWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA();
	bool CanPauseForHitReaction() const;
	void PauseForHitReaction();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void ScheduleTick();
	void TickAttack();
	// GA 가 시작한 Turn 이 끝났는지 확인하고, 플레이어가 허용 각도 밖이면 Turn 을 시작한다. 도는 중이거나 Turn 을 시작했으면 true.
	bool UpdateFacingTurn(ATerMinigunWalkerCharacter& Enemy);
	void BeginShooting(ATerMinigunWalkerCharacter& Enemy);
	void UpdateAimPoint(ATerMinigunWalkerCharacter& Enemy, float DeltaTime);
	// 조준점 → 조준 목표(AimTargetRotation). 총열 오차 보정도 쌓는다.
	void ApplyAim(ATerMinigunWalkerCharacter& Enemy, float DeltaTime);
	void UpdateFiringTurn(ATerMinigunWalkerCharacter& Enemy);
	void FireOnce(ATerMinigunWalkerCharacter& Enemy);
	void FinishWithEvent(FGameplayTag InEndEvent);
	// 대상이 바뀌거나 사라졌으면 TargetLost, 아니면 InEndEvent
	FGameplayTag ResolveEndEvent(FGameplayTag InEndEvent) const;
	void ResumeAfterHitReaction();

	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);

	TWeakObjectPtr<ATerMinigunWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;

	FTimerHandle TickTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	ETerMinigunAttackPhase Phase = ETerMinigunAttackPhase::SpinUp;
	FGameplayTag EndEvent;
	bool bPausedByHitReaction = false;
	bool bSendCompletionEvent = true;
	bool bStepTurning = false;   // GA 가 시작한 Turn 몽타주로 도는 중(정면 맞추기·사격 중)
	int32 FacingTurnCount = 0;   // 사격 전 플레이어 쪽으로 돈 횟수
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float ShotAccumulator = 0.f;
	double LastTickTime = 0.0;
	double FiringStartTime = 0.0;
	double SpinSoundEndTime = 0.0;   // 예열이 끝나는 시각(첫 탄)
	double AimPoseReadyTime = 0.0;
	double HiddenStartTime = -1.0;
	// 총구→플레이어 시야(CanSeeTarget) 결과. 트레이스는 VisibilityCheckInterval 마다 한 번만 한다.
	bool bTargetVisible = true;
	double NextVisibilityCheckTime = 0.0;
	FVector WalkInStart = FVector::ZeroVector;     // 첫 조준점(사격 시작 순간 총구가 가리키는 곳, 플레이어 거리)
	FVector AimPoint = FVector::ZeroVector;        // 현재 논리 조준점
	FVector PlayerAimLocation = FVector::ZeroVector;
};
