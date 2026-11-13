#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Engine/TimerHandle.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "World/Objective/TerObjectiveSignal.h"
#include "TerEventObjectiveReceiverComponent.generated.h"

class UTerEventHostComponent;
struct FTerWorldResetMessage;

/** One shown objective. Lives for its session, not for the Action that created it (D126). */
USTRUCT()
struct FTerEventObjectiveEntry
{
	GENERATED_BODY()

	/** None for a key-less TrackObjective entry. */
	UPROPERTY()
	FName Key;

	/** RequestId holds the entry id (the request that created it), so the UI identity survives later updates. */
	UPROPERTY()
	FTerObjectiveChangedMessage Snapshot;

	/** TrackObjective request currently counting into this entry. */
	UPROPERTY()
	FGuid TrackerRequestId;
};

/** A running TrackObjective request. */
USTRUCT()
struct FTerEventObjectiveOperation
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	FGuid EntryId;

	UPROPERTY()
	TObjectPtr<UTerObjectiveSignalObserver> Observer;
};

/** The Action that completed the last objective, waiting for the panel hold + fade (D127). */
USTRUCT()
struct FTerEventObjectiveFinish
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	TArray<FGuid> EntryIds;

	FTimerHandle Timer;
};

/** Shows session objectives and counts reusable player signals; contains no training-specific policy or quest persistence. */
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
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

	/** Extra time an Action waits after completing the last shown objective. Action timeouts must exceed it. */
	float GetCompletionWaitSeconds() const;

protected:
	/** Completed objectives keep their completed look this long before the panel starts fading. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective", meta=(ClampMin="0", Units="s"))
	float CompletedHoldSeconds = 0.6f;

	/** Panel fade duration once every shown objective completed. The next Dialogue node runs after hold + fade. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective", meta=(ClampMin="0", Units="s"))
	float FadeOutSeconds = 0.4f;

private:
	bool AcceptRequest(FGameplayTag Channel, const FTerDialogueActionRequest& Request) const;
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleTrack(const FTerDialogueActionRequest& Request);
	void HandleShow(const FTerDialogueActionRequest& Request);
	void HandleCompleteObjective(const FTerDialogueActionRequest& Request);
	void HandleSnapshotRequest(FGameplayTag Channel, const FTerObjectiveRequestMessage& Message);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void CountSignal(FGuid RequestId);
	FGuid FindEntry(FGuid SessionId, FName Key) const;
	FGuid AddEntry(const FTerDialogueActionRequest& Request, APlayerController* Player, FName Key, const FString& Title, int32 TargetCount);
	void ReopenEntry(FGuid EntryId);
	void FinishAfterEntryCompleted(const FTerDialogueActionRequest& Request);
	void HandleFinishTimer(FGuid RequestId);
	void Publish(const FTerObjectiveChangedMessage& Snapshot);
	void StopOperation(FGuid RequestId);
	void ClearFinish(FGuid RequestId);
	void RemoveEntry(FGuid EntryId);
	void ClearSession(FGuid SessionId);
	void ClearAll();
	void Complete(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error = FText());

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventObjectiveEntry> Entries;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventObjectiveOperation> Operations;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventObjectiveFinish> Finishing;

	FGameplayMessageListenerHandle TrackListener;
	FGameplayMessageListenerHandle ShowListener;
	FGameplayMessageListenerHandle CompleteListener;
	FGameplayMessageListenerHandle SnapshotListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
