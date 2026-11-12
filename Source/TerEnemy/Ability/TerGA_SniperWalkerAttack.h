#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_SniperWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class UAnimMontage;
class ATerCharacter;
class ATerSniperRifleWalkerCharacter;

/**
 * Sniper Walker 의 발견 상태 전체.
 * 플레이어 조준 추적 → 레이저와 에임이 닿으면 경고 진행 → 격발, 격발 간격 동안 추적을 반복한다.
 * 플레이어가 가려지거나 감지 범위를 벗어난 채 LoseTargetDelay 가 지나면 TargetLost 로 끝난다.
 */
UCLASS()
class TERENEMY_API UTerGA_SniperWalkerAttack : public UTerGameplayAbility {
	GENERATED_BODY()

public:
	UTerGA_SniperWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA();
	void PauseForLightReaction();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void TickAttack();
	void ScheduleTick();
	void UpdateAim(ATerSniperRifleWalkerCharacter& Enemy, const FVector& PlayerAimLocation, float DeltaTime);
	bool IsTrackingSuspended(const ATerSniperRifleWalkerCharacter& Enemy, double Now);
	bool UpdateWarning(ATerSniperRifleWalkerCharacter& Enemy, bool bCharging, float DeltaTime);
	void FireOnce(ATerSniperRifleWalkerCharacter& Enemy, const FVector& PlayerAimLocation);
	void FinishLostTarget();
	void ResetAimAcquire();
	void ResumeAfterLightReaction();

	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveFireMontage;

	TWeakObjectPtr<ATerSniperRifleWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;
	TWeakObjectPtr<UAnimInstance> EnemyAnimInstance;
	
	FTimerHandle TickTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float WarningProgress = 0.f;
	double LastTickTime = 0.0;
	double HiddenStartTime = -1.0;    // 플레이어가 가려지거나 범위를 벗어난 시각. 보이면 -1
	double SprintStartTime = -1.0;    // 플레이어가 Sprint 를 시작한 시각. Sprint 가 아니면 -1
	double BlinkStartTime = -1.0;     // 경고 진행도가 1 이 되어 레이저 깜빡임을 시작한 시각. 아니면 -1
	double AimPoseReadyTime = 0.0;    // AO 블렌드가 끝나 총열 오차를 보정값에 반영해도 되는 시각
	double AimPoseBlendInTime = 0.2;
	FVector CurrentAimDirection = FVector::ZeroVector; // 논리 조준 방향
	bool bAimReferenceCaptured = false;
	bool bAimLocked = false;          // 조준이 플레이어 방향 오차 안에 들어와 있는지
	bool bAimErrorValid = false;      // false 면 다음 조준 갱신에서 현재 조준으로 남은 오차를 다시 잡는다(재조준 시작)
	FRotator AimError = FRotator::ZeroRotator; // 플레이어 방향 대비 남은 조준 오차. 0 으로 보간한다.
	bool bOccludedTrackingDone = false; // 가려진 뒤 레이저가 장애물에 막혀 추적을 멈췄는지
	bool bPausedByLightReaction = false;
	bool bSendCompletionEvent = true;
	bool bLostTarget = false;
};
