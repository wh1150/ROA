#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Event/TerEventTrainingPayload.h"
#include "TerEventTrainingReceiverComponent.generated.h"

class APawn;
class UTerEventHostComponent;
class UTerQTEGate;
struct FTerCombatDefenseMessage;
struct FTerQTECueMessage;
struct FTerWorldResetMessage;

USTRUCT()
struct FTerEventTrainingOperation
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	FTerEventTrainingDemoPayload Payload;

	UPROPERTY()
	TWeakObjectPtr<AActor> Dummy;

	UPROPERTY()
	TWeakObjectPtr<APawn> Player;

	UPROPERTY()
	TObjectPtr<UTerQTEGate> Gate;

	int32 Attempts = 0;
	bool bAttackRunning = false;
	bool bCueHandled = false;
	FTimerHandle RetryTimer;
	FDelegateHandle EndedHandle;
};

/**
 * Runs TrainingDemo (D24, D120~D123): a dummy attack whose QTE cue stops time until the right input,
 * then completes on the real defense result against that dummy, retrying up to MaxAttempts.
 * Time stop, montage freeze and prompt belong to the reusable QTE gate.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventTrainingReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventTrainingReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleCue(FGameplayTag Channel, const FTerQTECueMessage& Message);
	void HandleDefense(FGameplayTag Channel, const FTerCombatDefenseMessage& Message);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void HandleAttackEnded(bool bCancelled, FGuid RequestId);
	void StartAttempt(FGuid RequestId);
	void ScheduleAttempt(FGuid RequestId, float Delay);
	void Fail(FGuid RequestId, const FText& Error, bool bStopDummy);
	void Cleanup(FGuid RequestId, bool bStopDummy);
	void ClearAll();
	void Complete(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error = FText());

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventTrainingOperation> Operations;

	FGameplayMessageListenerHandle ActionListener;
	FGameplayMessageListenerHandle CueListener;
	FGameplayMessageListenerHandle DefenseListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
