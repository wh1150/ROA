#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerGA_SpearWalkerCharge.generated.h"

struct FPathFollowingResult;
class ATerCharacter;
class UTerDamageReceiverComponent;
struct FTerDamageResolution;
struct FTerCombatHitData;
struct FTerGameplayEffectContext;
class ATerMeleeWalkerCharacter;

UCLASS()
class TERENEMY_API UTerGA_SpearWalkerCharge : public UTerGameplayAbility {
	GENERATED_BODY()

public:
	UTerGA_SpearWalkerCharge();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void StartChargeLoop();
	void AbortChargeGA();
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	
private:
	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride);

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	void FinishAttack(bool bWasCancelled);
	void BeginChargeFinisher();
	void HandlePlayerCombatResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution);
	void ApplyRepeatChargeDamage();
	void HandleChargeMoveFinished(const FPathFollowingResult& Result);
	void CheckRotationInLoop();
	
	TWeakObjectPtr<ATerMeleeWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> RepeatTarget;
	TWeakObjectPtr<UTerDamageReceiverComponent> BoundDamageReceiver;
	TWeakObjectPtr<UAnimInstance> ChargeAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousChargeRootMotionMode = ERootMotionMode::RootMotionFromMontagesOnly;
	FDelegateHandle CombatResolvedHandle;
	FTimerHandle RepeatDamageTimerHandle;
	FTimerHandle CheckRotationTimerHandle;
	FHitResult InitialChargeHit;
	FGameplayTag RepeatReactionStage;
	
	UPROPERTY(Transient)
	FTerHitVFXRequest RepeatHitVFX;
	
	bool bChargeHitConfirmed = false;
	bool bRepeatDamageStarted = false;
	bool bChargeFinisherStarted = false;
	bool bRepeatStartedWithGuard = false;
	bool bInitialChargeAlignmentCompleted = false;
	
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float ChargeSpeed = 900.f;
	float ChargeAcceptanceRadius = 10.f;
	float MaxFinishTravelDistance = 300.f;
	float FinishDistanceOffset = 200.f;
	float PrevYawInLoop = 0.f;
	float AccumulatedYawInLoop = 0.f;
	float MaxYawRotationAngleInLoop = 100.f;
	
	int32 RemainingRepeatHits = 0;
};
