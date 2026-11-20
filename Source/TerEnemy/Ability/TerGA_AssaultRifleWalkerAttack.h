#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "Squad/ARSquad/TerARSquadTypes.h"
#include "TerGA_AssaultRifleWalkerAttack.generated.h"

struct FTerCombatReactionResult;
class UAnimMontage;
class ATerCharacter;
class ATerAssaultRifleWalkerCharacter;

UCLASS()
class TERENEMY_API UTerGA_AssaultRifleWalkerAttack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGA_AssaultRifleWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA(bool bNotifyStateTree = false);
	void PauseForLightReaction();
	bool TryRepositionPerfectFire();
	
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
	void ResumeAfterLightReaction();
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
	bool bPausedByLightReaction = false;
	bool bSendCompletionEvent = true;
	bool bPerfectBurstDodged = false;
	bool bFireWarningActive = false;
	bool bRestartFireWarningAfterReaction = false;
	bool bRepositionRequested = false;
	double AimWaitDeadline = 0.0;
	int32 ShotsFired = 0;
	int32 ShotsPerBurst = 3;
	int32 PlayerHitCount = 0;
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float BurstLeadTime = 1.f;
	float FireWarningDuration = 0.4f;
};
