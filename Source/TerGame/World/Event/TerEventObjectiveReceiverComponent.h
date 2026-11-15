#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "TerEventObjectiveReceiverComponent.generated.h"

class UTerEventHostComponent;
class UTerObjectiveTrackerComponent;
struct FTerWorldResetMessage;

USTRUCT()
struct FTerEventObjectiveOperation
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	TObjectPtr<UTerObjectiveTrackerComponent> Tracker;

	UPROPERTY()
	TArray<FGuid> PresentationIds;

	FTimerHandle Timer;
	bool bFinishing = false;
};

/** Action waits and presentation timers only; persistent objective state belongs to the player. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventObjectiveReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventObjectiveReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;
	float GetCompletionWaitSeconds() const;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective", meta=(ClampMin="0", Units="s"))
	float CompletedHoldSeconds = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective", meta=(ClampMin="0", Units="s"))
	float FadeOutSeconds = 0.4f;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void PumpOperations();
	void ProcessOperation(FGuid RequestId);
	void HandleFinishTimer(FGuid RequestId);
	void StopOperation(FGuid RequestId);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void Complete(FTerDialogueActionRequest Request, bool bSuccess, const FString& Error = FString());

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventObjectiveOperation> Operations;

	/** Retained beyond immediate Actions so Release also clears their event publications. */
	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UTerObjectiveTrackerComponent>> SessionTrackers;

	TSet<TWeakObjectPtr<UTerObjectiveTrackerComponent>> BoundTrackers;

	TArray<FGameplayMessageListenerHandle> ActionListeners;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
	bool bPumping = false;
	bool bPumpAgain = false;
};
