#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerWalkerCharacter.h"
#include "World/Event/TerEventTrainingDummy.h"
#include "TerTrainingDummyCharacter.generated.h"

class UAIAttackTraceComponent;
class UAnimMontage;
struct FTerWorldResetMessage;

/**
 * Tutorial dummy (D25, D118): no AI; it idles until the training receiver requests an authored attack,
 * which runs through the normal enemy trace and hit dispatch so just dodge / perfect guard judge it for real.
 * Health damage is off by default (D32, D119); poise damage stays so a hit is still judged and reacted to.
 */
UCLASS()
class TERENEMY_API ATerTrainingDummyCharacter : public ATerWalkerCharacter, public ITerEventTrainingDummy
{
	GENERATED_BODY()

public:
	ATerTrainingDummyCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;

	virtual bool StartTrainingAttack(FName AttackId, APawn* Target) override;
	virtual bool HasTrainingAttack(FName AttackId) const override;
	virtual void StopTrainingAttack() override;
	virtual bool IsTrainingAttackActive() const override;
	virtual float GetTrainingRetryDelay() const override;
	virtual FTerTrainingAttackEnded& OnTrainingAttackEnded() override;

	UAnimMontage* GetPendingTrainingMontage() const;
	float GetTrainingHealthDamage() const;
	float GetTrainingPoiseDamage() const;
	/** Called by the training attack ability after it ended. */
	void NotifyTrainingAttackEnded(bool bCancelled);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UAIAttackTraceComponent> AttackTrace;

protected:
	virtual void InitAbilitySystemComponent() override;

	/** AttackId (Dialogue payload) -> attack montage. Montages need AI Attack Trace notifies and a QTE Cue notify. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training")
	TMap<FName, TObjectPtr<UAnimMontage>> TrainingAttacks;

	/** Off by default: tutorial hits must not kill the player (D32). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training")
	bool bDealHealthDamage = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training", meta=(ClampMin="0", EditCondition="bDealHealthDamage"))
	float HealthDamage = 10.0f;

	/** Must stay above zero: a hit without health and poise damage is dropped before any defense judgement. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training", meta=(ClampMin="0.01"))
	float PoiseDamage = 10.0f;

	/** World-time delay before a failed demonstration attack is repeated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training", meta=(ClampMin="0", Units="s"))
	float RetryDelay = 1.0f;

	/** Off: player attacks pass through, so the demonstration cannot be interrupted and the dummy cannot die. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Training")
	bool bAcceptPlayerHits = false;

private:
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> PendingTrainingMontage;

	FTerTrainingAttackEnded TrainingAttackEnded;
	FGameplayMessageListenerHandle ResetListener;
};
