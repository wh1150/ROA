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
enum class ECrowdSimulationState : uint8;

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

	// --------- 평시(플레이어 미발견) 이동: 순찰 스쿼드 지휘 또는 배회 ---------
	// 배회하거나 순찰 스쿼드에 속해 평시에 움직이는가. 이때 복귀는 이동 없이 바로 끝나고 평시 이동이 자리를 잡는다.
	bool UsesIdleMovement() const;
	// Idle 상태 진입/이탈에서 부른다.
	void StartIdleMovement();
	void StopIdleMovement();
	bool IsIdleMovementActive() const { return bIdleMovementActive; }
	// 순찰 액터가 지휘하는 이동. 평시 이동 중일 때만 받는다.
	bool RequestIdleMoveTo(const FVector& Goal, float Speed, bool bStopOnFinish);
	bool HasIdleMoveRequest() const { return IdleMoveRequestID.IsValid(); }
	
	// 플레이어가 멀어 평시 이동을 잠시 멈출 때(순찰 액터 또는 혼자 배회 거리 판정). 멈춘 동안 CMC Tick 도 끈다.
	void SetIdleMovementPaused(bool bPaused);
	bool IsIdleMovementPaused() const { return bIdleMovementPaused; }
	
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	/** 플레이어만 적대로 본다. 다른 Walker를 시야 대상으로 잡으면 시야 트레이스 예산을 소모해 플레이어 인식이 늦어진다. */
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

protected:
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result);
	virtual void ClearCombatDelegates();
	void BroadcastPlayerLost();
	/** 순찰 스쿼드의 다른 멤버가 아직 타깃을 인식 범위 안에 두고 있는가 */
	bool IsPatrolSquadTrackingPlayer() const;
	/** 놓침 거리를 넘었고 순찰 스쿼드도 전원 놓쳤으면 true. 스쿼드가 추적 중이면 혼자 놓치지 않고 전투를 이어간다. */
	bool ShouldLosePlayer(float Distance, float LoseDistance) const;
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

	/** 순찰 스쿼드 없이 혼자 배회하는 walker 가 플레이어에게서 이 거리보다 멀면 멈춘다. 0 이면 쓰지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category="AI|Idle Movement", meta=(Units="cm", ClampMin="0.0"))
	float LoneSleepDistance = 6000.f;

	/** 멈춘 혼자 배회 walker 를 다시 움직이는 거리. LoneSleepDistance 보다 작게 두어 경계에서 켜졌다 꺼지지 않게 한다. */
	UPROPERTY(EditDefaultsOnly, Category="AI|Idle Movement", meta=(Units="cm", ClampMin="0.0"))
	float LoneWakeDistance = 5000.f;
	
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

	// --------- 발견 지점 이탈 복귀 ---------
	// 발견 위치에서 MaxEngageDistance 보다 멀어지면 복귀를 요청한다.
	void CheckEngageLeash();
	FTimerHandle EngageLeashTimerHandle;
	// 플레이어를 발견한 순간의 자기 위치. 복귀 목적지로 쓴다.
	FVector EngageOrigin = FVector::ZeroVector;
	bool bHasEngageOrigin = false;
	// 복귀 이동 중. 피격 외의 감지(시야·소리)로는 다시 교전하지 않는다.
	bool bReturningHome = false;

	void ApplyIdleMoveSettings(float Speed);
	void SwitchCrowdSimulation(ECrowdSimulationState NewState);
	void ScheduleWanderMove();
	void RequestWanderMove();
	void UpdateLoneSleep();
	FTimerHandle WanderWaitTimerHandle;
	FTimerHandle LoneSleepCheckTimerHandle;
	FTimerHandle IdleSleepTickOffTimerHandle;
	FAIRequestID IdleMoveRequestID = FAIRequestID::InvalidRequest;
	bool bIdleMovementActive = false;
	bool bWandering = false; // 순찰 액터의 지휘 없이 각자 배회 중인가
	bool bIdleMovementPaused = false;
	bool bSleepMeshTickDisabled = false; // 잠든 동안 이 컨트롤러가 메시 틱을 껐는가 (깨울 때 이 경우만 다시 켠다)
	float SavedGroundFriction = 0.f; // 평시 이동 동안 바꾼 방향 전환 값을 되돌리기 위한 원래 값
	FRotator SavedRotationRate = FRotator::ZeroRotator;

	FGameplayMessageListenerHandle PlayerAttackListener;
	virtual void HandlePlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	
	FDelegateHandle PlayerDeathHandle;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerDeathAbilitySystem;
	void HandlePlayerDeathChanged(const FGameplayTag Tag, int32 NewCount);

};
