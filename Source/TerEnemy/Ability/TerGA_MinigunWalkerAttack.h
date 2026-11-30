#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_MinigunWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class UAnimMontage;
class ATerCharacter;
class ATerMinigunWalkerCharacter;

UENUM()
enum class ETerMinigunAttackPhase : uint8
{
	SpinUp,     // 낮춤 자세로 총열 예열, 플레이어가 정면 밖이면 낮춤 Turn 으로 먼저 돈다(낮춤 AO 가 플레이어를 따라감)
	BackStep,   // 물러나며 조준 자세로 든다(AO 없음)
	Raise,      // 뒤에 공간이 없으면 제자리에서 든다(AO 없음)
	Facing,     // AO 없이 Turn 으로 몸을 플레이어에게 돌린다. AO 로 쏠 수 있는 각도면 사격 시작
	Firing,     // 사격. 조준 AO 가 총구가 가리키던 곳에서 플레이어로 서서히 돈 뒤 따라간다
	Aligning,   // 80%·대상 상실: 쏘기를 멈추고 하체 Turn 으로 몸을 상체(AO) 방향에 맞추고 AO 를 0 으로
	Lowering,   // AO 를 끈 정면 자세에서 총을 내리는 중
	Overheat,   // 100%: 과열 몽타주
};

/**
 * Minigun Walker 사격 한 번(예열 → 들며 사격 → 열이 찰 때까지 연사 → 멈춤).
 * 끝나는 이유를 StateTree 이벤트로 보낸다:
 *  - 80%(플레이어가 멀다): Enemy_MinigunHeatVent → 옆으로 이동 후 다시 사격
 *  - 100%(80% 때 플레이어가 PushToOverheatRange 안): Enemy_MinigunOverheated → 자리 다시 잡기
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
	bool IsBackStepping() const { return IsActive() && Phase == ETerMinigunAttackPhase::BackStep; }

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void ScheduleTick();
	void TickAttack();
	void BeginBackStep(ATerMinigunWalkerCharacter& Enemy);
	void BeginRaise(ATerMinigunWalkerCharacter& Enemy);
	void BeginFacing(ATerMinigunWalkerCharacter& Enemy);
	void TickFacing(ATerMinigunWalkerCharacter& Enemy, double Now);
	// GA 가 시작한 Turn 이 끝났는지 확인하고, 플레이어가 허용 각도 밖이면 Turn 을 시작한다. 도는 중이거나 Turn 을 시작했으면 true.
	bool UpdateFacingTurn(ATerMinigunWalkerCharacter& Enemy);
	void BeginShooting(ATerMinigunWalkerCharacter& Enemy);
	void BeginAligning(FGameplayTag InEndEvent);
	void TickAligning(ATerMinigunWalkerCharacter& Enemy);
	void HandleBackStepMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void UpdateAimPoint(ATerMinigunWalkerCharacter& Enemy, float DeltaTime);
	// 조준점 → 조준 목표(AimTargetRotation). bAccumulateFeedback 이 false 면 총열 오차 보정을 쌓지 않는다(내리는 중).
	void ApplyAim(ATerMinigunWalkerCharacter& Enemy, float DeltaTime, bool bAccumulateFeedback);
	void UpdateFiringTurn(ATerMinigunWalkerCharacter& Enemy);
	void FireOnce(ATerMinigunWalkerCharacter& Enemy);
	void BeginLowering(FGameplayTag InEndEvent);
	void BeginOverheat(ATerMinigunWalkerCharacter& Enemy);
	void FinishWithEvent(FGameplayTag InEndEvent);
	// 대상이 바뀌거나 사라졌으면 TargetLost, 아니면 InEndEvent
	FGameplayTag ResolveEndEvent(FGameplayTag InEndEvent) const;
	void HandleLowerFinished();
	void ResumeAfterHitReaction();

	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);

	void HandleOverheatMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	TWeakObjectPtr<ATerMinigunWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;

	FTimerHandle TickTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	ETerMinigunAttackPhase Phase = ETerMinigunAttackPhase::SpinUp;
	FGameplayTag EndEvent;
	bool bPausedByHitReaction = false;
	bool bSendCompletionEvent = true;
	bool bPushToOverheat = false;
	bool bAimReferenceCaptured = false;
	bool bStepTurning = false;   // GA 가 시작한 Turn 몽타주로 도는 중(정면 맞추기·사격 중·끝 정렬)
	int32 FacingTurnCount = 0;   // 사격 전 플레이어 쪽으로 돈 횟수(예열 중 낮춤 Turn + 든 뒤 Turn)
	bool bAlignTurnStarted = false;
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float ShotAccumulator = 0.f;
	double LastTickTime = 0.0;
	double PhaseStartTime = 0.0;
	double FiringStartTime = 0.0;
	double RaiseEndTime = 0.0;       // 제자리 들기(Raise)가 끝나는 시각
	double SpinUpWait = 0.0;         // 예열(낮춤 자세로 기다림) 길이. 예열 끝 = 첫 탄이 되도록 정한다.
	double SpinSoundEndTime = 0.0;   // 예열이 끝나는 시각(예열 길이가 0 이면 0)
	bool bPlannedBackStep = false;
	double AimPoseReadyTime = 0.0;
	double HiddenStartTime = -1.0;
	// 총구→플레이어 시야(CanSeeTarget) 결과. 트레이스는 VisibilityCheckInterval 마다 한 번만 한다.
	bool bTargetVisible = true;
	double NextVisibilityCheckTime = 0.0;
	FTimerHandle LowerTimerHandle;
	FVector WalkInStart = FVector::ZeroVector;     // 첫 조준점(사격 시작 순간 총구가 가리키는 곳, 플레이어 거리)
	FVector AimPoint = FVector::ZeroVector;        // 현재 논리 조준점
	FVector PlayerAimLocation = FVector::ZeroVector;
};
