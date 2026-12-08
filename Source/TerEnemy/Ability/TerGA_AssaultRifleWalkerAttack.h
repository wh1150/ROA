#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "Squad/ARSquad/TerARSquadTypes.h"
#include "TerGA_AssaultRifleWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class UAnimMontage;
class ATerCharacter;
class ATerAssaultRifleWalkerCharacter;

UCLASS(Blueprintable)
class TERENEMY_API UTerGA_AssaultRifleWalkerAttack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGA_AssaultRifleWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA(bool bNotifyStateTree = false);
	// Strafe 중 시야를 잃어 중단. 남은 Strafe 시간을 저장해 다음 공격에서 이어서 쓴다.
	void AbortForSightLoss();
	// 사격권 없이(None) Strafe 중인 공격인지. 이 경우 공격을 다시 시작하지 않고 바로 사격으로 바꿀 수 있다.
	bool CanGrantFireOrderNow() const;
	// 진행 중인 None 공격에서 스쿼드에 사격 지시를 다시 받아, Strafe를 끝내고 바로 사격한다. B안 사격권 순환에서 쓴다.
	bool GrantFireOrderNow();
	void PauseForHitReaction();
	bool TryRepositionPerfectFire();
	int32 GetSelectedShotCount() const { return ShotsPerBurst; }
	int32 GetPrecisionShotCount() const { return PrecisionShotsPerBurst; }

	// --- 연사 탄 수 설정 -----------------------------
	/** 일반 사격의 최소 탄 수. 기본값은 3발이며 최소 1발이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Burst", meta = (ClampMin = "1", DisplayName = "Minimum Shot Count"))
	int32 MinShotsPerBurst = 3;

	/** 일반 사격의 최대 탄 수. 기본값은 3발이며 최소 탄 수 이상으로 적용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Burst", meta = (ClampMin = "1", DisplayName = "Maximum Shot Count"))
	int32 MaxShotsPerBurst = 3;

	/** 집중·필중 사격의 최소 탄 수. 기본값은 3발이며 최소 1발이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Burst", meta = (ClampMin = "1", DisplayName = "Minimum Precision Shot Count"))
	int32 MinPrecisionShotsPerBurst = 3;

	/** 집중·필중 사격의 최대 탄 수. 기본값은 3발이며 최소 탄 수 이상으로 적용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Burst", meta = (ClampMin = "1", DisplayName = "Maximum Precision Shot Count"))
	int32 MaxPrecisionShotsPerBurst = 3;
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	enum class ECurrentFireState : uint8 {
		None,
		Normal,
		Focused,
		Perfect
	};
	
	void StartFocusedFire();
	void StartPerfectFire();
	void StopStrafeAndSelectNextTask();
	void FireOnce();
	void FinishAttack();
	void ResumeAfterHitReaction();
	bool TraceCombatLine(const ATerAssaultRifleWalkerCharacter& Enemy, const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* IgnoredActor = nullptr) const;

	void PlaySitDown();
	void PlayStandUp();
	void OnSitDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnStandUpMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnSitDownMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnStandUpMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnStandingFireMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void StartFireWarning();
	void StopPostureMontage();
	// 집중 / 필중 사격 중 플레이어가 가려졌으면 Retry를 다시 예약해 잠시 기다리고, 계속 안 보이면 공격을 끝낸다(필중은 일어선 뒤).
	// 기다리거나 종료를 시작했으면 true.
	bool WaitWhileTargetHidden(void (UTerGA_AssaultRifleWalkerAttack::*Retry)());
	
	UFUNCTION()
	void HandleReaction(FTerCombatReactionResult Result, FVector AttackDirection);
	
	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);
	
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActivePostureMontage;

	FTerARFireOrder FireOrder;
	TWeakObjectPtr<ATerAssaultRifleWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;
	TWeakObjectPtr<UAnimInstance> EnemyAnimInstance;
	
	FTimerHandle BurstTimerHandle;
	FTimerHandle StrafeEndTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	bool bResumeStrafeAfterReaction = false;
	bool bPausedByHitReaction = false;
	bool bSendCompletionEvent = true;
	bool bPerfectBurstDodged = false;
	bool bFireWarningActive = false;
	bool bRestartFireWarningAfterReaction = false;
	bool bRepositionRequested = false;
	double AimWaitDeadline = 0.0;
	double HiddenTargetDeadline = 0.0;
	int32 ShotsFired = 0;
	int32 ShotsPerBurst = 0;
	int32 PrecisionShotsPerBurst = 0;
	int32 PlayerHitCount = 0;
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float BurstLeadTime = 1.f;
	float FireWarningDuration = 0.4f;
};
