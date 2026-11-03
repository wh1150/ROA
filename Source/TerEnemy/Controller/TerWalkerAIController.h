// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerWalkerAIController.generated.h"

class ATerCharacter;
struct FTerPlayerAttackStartedMessage;
struct FGameplayTag;
class ATerWalkerCharacter;
struct FAIStimulus;
class UStateTree;
class UStateTreeAIComponent;
class UAISenseConfig_Sight;
class UAbilitySystemComponent;
struct FPathFollowingResult;

DECLARE_DELEGATE_OneParam(FOnChargeMoveFinished, const FPathFollowingResult&);

UCLASS()
class TERENEMY_API ATerWalkerAIController : public AAIController {
	GENERATED_BODY()

public:
	ATerWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<ATerCharacter> TargetPlayer;
	
	UPROPERTY()
	TObjectPtr<ATerWalkerCharacter> ControlledEnemy;
	
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStateTreeAIComponent> StateTreeAIComponent;
	
	void SendAIEvent(const FGameplayTag EventTag) const;
	void SetCombatTarget(ACharacter* Player);
	bool StartApproach();
	bool StartChase();
	void CheckApproachDistance();
	void CheckNeedChase();
	bool StartBackStep();
	bool StartStrafe();
	bool DecideAndRequestApproachOrStrafe();
	void CancelCombatMovement();
	bool ReturnHome();
	EPathFollowingRequestResult::Type StartChargeMovement(float AcceptanceRadius);
	void StopChargeMovement();
	void HandleWalkerDeath();
	
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
	
	FOnChargeMoveFinished OnChargeMoveFinished;
	
protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAIPerceptionComponent> AIPerception;
	
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;
	
	UPROPERTY(EditDefaultsOnly, Category="AI")
	TObjectPtr<UStateTree> StateTreeAsset;
	
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	
private:
	void ClearPlayerDeathSubscription();
	void CleanupPossession();
	void BroadcastPlayerLost();
	
	FTimerHandle CheckApproachDistanceTimerHandle;
	FTimerHandle CheckNeedChaseTimerHandle;
	FTimerHandle CheckPlayerInZOffsetTimerHandle;
	FTimerHandle PlayerDeathReturnHomeTimerHandle;
	
	FAIRequestID ApproachRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID BackStepRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID StrafeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ChaseRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ReturnHomeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ChargeRequestID = FAIRequestID::InvalidRequest;
	
	float CurrentMinAttackStartDistance = 0.f;
	FVector CurrentStrafeGoal = FVector::ZeroVector;
	
	FGameplayMessageListenerHandle PlayerAttackListener;
	void HandlePlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	
	FDelegateHandle PlayerDeathHandle;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerDeathAbilitySystem;
	void HandlePlayerDeathChanged(const FGameplayTag Tag, int32 NewCount);

};
