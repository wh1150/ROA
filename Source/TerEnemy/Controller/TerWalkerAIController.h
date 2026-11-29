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
class UAISenseConfig_Hearing;
struct FPathFollowingResult;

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
	bool SetCombatTarget(ACharacter* Player);
	bool TryReacquirePerceivedPlayer();
	virtual void CancelCombatMovement();
	bool ReturnHome();
	void HandleWalkerDeath();
	
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	/** 플레이어만 적대로 본다. 다른 Walker를 시야 대상으로 잡으면 시야 트레이스 예산을 소모해 플레이어 인식이 늦어진다. */
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

protected:
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result);
	virtual void ClearCombatDelegates();
	void BroadcastPlayerLost();
	/** 이동 없이 전투 타깃과 타깃 관련 구독만 해제한다. */
	void ClearCombatTarget();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAIPerceptionComponent> AIPerception;
	
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;
	
	UPROPERTY(EditDefaultsOnly, Category="AI")
	TObjectPtr<UStateTree> StateTreeAsset;
	
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	/** 부채꼴 시야 전체 각도(좌우 합). 엔진 값(PeripheralVisionAngleDegrees)은 이 절반이다. */
	UPROPERTY(EditDefaultsOnly, Category="AI|Perception", meta=(Units="deg", ClampMin="0.0", ClampMax="360.0"))
	float SightConeAngle = 120.f;

	/** 시야 밖이라도 플레이어 대시·점프를 알아차리는 원형 반경 */
	UPROPERTY(EditDefaultsOnly, Category="AI|Perception", meta=(Units="cm", ClampMin="0.0"))
	float NoiseAwarenessRadius = 1000.f;

	/** 켜면 벽 너머의 대시·점프는 알아차리지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category="AI|Perception")
	bool bNoiseRequiresLineOfSight = false;
	
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

private:
	void ClearPlayerDeathSubscription();
	void CleanupPossession();
	void HandleSpawnAppearanceChanged(const FGameplayTag Tag, int32 Count);
	void StartStateTreeAfterAppearance();
	void ClearSpawnAppearanceSubscription();
	void HandleHeardPlayer(ATerCharacter* Player, const FAIStimulus& Stimulus);
	bool IsNoiseBlockedByWorld(const FVector& NoiseLocation, const ATerCharacter& Player) const;
	
	TWeakObjectPtr<UAbilitySystemComponent> SpawnAppearanceAbilitySystem;
	FDelegateHandle SpawnAppearanceHandle;
	FTimerHandle DeferredStateTreeStart;
	void ClearTargetPlayer();
	
	FTimerHandle CheckPlayerInZOffsetTimerHandle;
	FTimerHandle PlayerDeathReturnHomeTimerHandle;
	
	FAIRequestID ReturnHomeRequestID = FAIRequestID::InvalidRequest;

	FGameplayMessageListenerHandle PlayerAttackListener;
	virtual void HandlePlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	
	FDelegateHandle PlayerDeathHandle;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerDeathAbilitySystem;
	void HandlePlayerDeathChanged(const FGameplayTag Tag, int32 NewCount);

};
