#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_RifleWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class UNiagaraComponent;
class UAnimMontage;
class ATerCharacter;
class ATerRifleWalkerCharacter;

UCLASS()
class TERENEMY_API UTerGA_RifleWalkerAttack : public UTerGameplayAbility {
	GENERATED_BODY()
	
public:
	UTerGA_RifleWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA();
	void PauseForLightReaction();
	void OnAimRepositionFinished(bool bMoveSucceeded);
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	
private:
	void StartWarning();
	void FireOnce();
	void FinishAttack();
	void TraceFire();
	void UpdateLaserNiagaraVariable();
	void StopLaserWarning();
	void ResumeAfterLightReaction();
	void StartStrafePhase();
	bool TraceCombatLine(const ATerRifleWalkerCharacter& Enemy, const FVector& TraceEnd, FHitResult& OutHit) const;
	void UpdateAimAndLaser();
	void TickLaserUpdate();
	void BeginBurst();
	void BeginAimReposition();
	void ResumeAfterAimReposition();
	void CheckAimLineOfSight();
	bool IsAimLineBlockedBeforePlayer(const ATerRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const;
	
	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);
	
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveLaserComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveFireMontage;
	
	TWeakObjectPtr<ATerRifleWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;
	
	enum class EAttackPhase : uint8
	{
		Strafing,
		Warning,
		WaitingForBurst,
		Firing,
		Repositioning
	};

	FTimerHandle AttackPhaseTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	FTimerHandle LaserUpdateTimerHandle;
	EAttackPhase AttackPhase = EAttackPhase::Strafing;
	bool bWarningFinished = false;
	bool bPausedByLightReaction = false;
	bool bSendCompletionEvent = true;
	bool bAimReferenceCaptured = false; // AO 블렌드 완료 후 조준 자세의 총열 선으로 기준점을 다시 잡았는지
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float LaserLength = 0.f;
	double LightReactionStartTime = 0.0;
	double WarningStartTime = 0.0;
	double LastAimUpdateTime = 0.0;
	double AimPoseReadyTime = 0.0; // AO 블렌드가 끝나 총열 오차를 보정값에 반영해도 되는 시각
	double AimPoseBlendInTime = 0.2;
	double NextAimBlockCheckTime = 0.0;
	float RepositionRemainingTime = 0.f; // Reposition 시작 시 경고·Strafe 대기에 남아 있던 시간
	EAttackPhase RepositionReturnPhase = EAttackPhase::Strafing; // Reposition 후 돌아갈 단계
	int32 FireCount = 0;
	int32 AimRepositionAttempts = 0;
	FVector CurrentTraceStart = FVector::ZeroVector;
	FVector CurrentAimDirection = FVector::ZeroVector; // 논리 조준 방향 (사격 중 느린 추적 계산용)
	FVector LaserDirection = FVector::ZeroVector;      // 레이저·사격·머즐 플래시에 쓰는 실제 총열 방향
};
