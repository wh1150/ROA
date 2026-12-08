#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "TimerManager.h"
#include "TerPlayerCombatStateComponent.generated.h"

class ATerCharacter;
class UAbilitySystemComponent;
struct FGameplayEventData;
struct FTerEnemyPlayerDetectedMessage;
struct FTerEnemyPlayerLostMessage;
struct FTerEnemyDeathMessage;

/** Pawn-local combat evidence, transition notifications and combat music selection. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerCombatStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerCombatStateComponent();

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsInCombat() const;
	void GetCombatOpponents(TArray<TObjectPtr<AActor>>& OutOpponents) const;

	void SetDebugCombatOverride(bool bEnabled, bool bForcedInCombat);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat", meta=(ClampMin="0.0"))
	float ExitGraceSeconds = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat", meta=(ClampMin="0.0"))
	float ExchangeExpireSeconds = 8.0f;

	/** 기존 Blueprint에 저장된 일반 전투 음악 설정. 현재 지역 음악 선택에는 사용하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Music", meta=(Categories="Ter.Sound"))
	FGameplayTag DefaultCombatMusicTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Music", meta=(ClampMin="0.0"))
	float MusicFadeInSeconds = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Music", meta=(ClampMin="0.0"))
	float MusicFadeOutSeconds = 2.0f;

private:
	friend class ATerCharacter;

	struct FEnemyEvidence
	{
		TWeakObjectPtr<AActor> Enemy;
		bool bDetected = false;
		double LastExchangeTime = -TNumericLimits<double>::Max();
	};

	void InitializeWithAbilitySystem(UAbilitySystemComponent* AbilitySystem);
	void UninitializeFromAbilitySystem();
	bool HasCurrentAvatar() const;
	bool CanProcessInput() const;
	bool IsPlayerDead() const;
	bool IsLivingEnemy(const AActor* Enemy) const;
	FEnemyEvidence& FindOrAddEnemy(AActor* Enemy);
	void HandleDetected(FGameplayTag Channel, const FTerEnemyPlayerDetectedMessage& Message);
	void HandleLost(FGameplayTag Channel, const FTerEnemyPlayerLostMessage& Message);
	void HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message);
	void HandleExchange(FGameplayTag EventTag, const FGameplayEventData* Payload);
	void HandlePlayerDeath(FGameplayTag Tag, int32 NewCount);
	void ResetForDeath();
	void EvaluateCombat();
	void HandleExitGraceElapsed();
	void UpdateCombatState();
	void SetCombatState(bool bNewInCombat);
	void PublishCombatOpponents();
	void UpdateMusic();
	void ClearTimers();

	TArray<FEnemyEvidence> Enemies;
	TArray<TWeakObjectPtr<AActor>> PublishedOpponents;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerASC;
	FGameplayTagContainer ExchangeEventTags;
	FGameplayTag LastRequestedMusicTag;
	FDelegateHandle ExchangeEventHandle;
	FDelegateHandle DeathTagHandle;
	FGameplayMessageListenerHandle DetectedListener;
	FGameplayMessageListenerHandle LostListener;
	FGameplayMessageListenerHandle EnemyDeathListener;
	FTimerHandle ExitGraceTimer;
	FTimerHandle ExchangeExpiryTimer;
	FTimerHandle SafetyTimer;
	uint32 StateRevision = 0;
	bool bAcceptingInput = false;
	bool bUninitializing = false;
	bool bEndingPlay = false;
	bool bEvidenceInCombat = false;
	bool bInCombat = false;
	bool bOwnsInCombatTag = false;
	bool bDebugOverrideEnabled = false;
	bool bDebugInCombat = false;
};
