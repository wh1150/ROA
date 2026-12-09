#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TimerManager.h"
#include "TerEventTransitionReceiverComponent.generated.h"

class UTerEventHostComponent;
class UTerEventTransitionDefinition;
class ATerAreaTransitionPresenter;
class ATerPlayerController;
class APawn;
struct FStreamableHandle;
struct FTerEventRole;
struct FTerSaveOperationCompletedMessage;
struct FTerLeaveGameStateMessage;
enum class ETerWorldStreamingStatus : uint8;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventTransitionReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventTransitionReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	enum class EPhase : uint8
	{
		Preparing,
		Cover,
		Loading,
		Activating,
		Swapping,
		WaitingToReveal,
		Reveal,
		RollingBack
	};
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleWaitTransition(const FTerDialogueActionRequest& Request);
	void HandleOpenLevel(const FTerDialogueActionRequest& Request);
	void HandleOpenLevelSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	void FinishOpenLevelSave(bool bQueueLoad);
	void TryOpenLevel();
	/** SetReturnRest: point Continue at a RestCatalog entry, then wait for the auto save. Never rolls back memory. */
	void HandleSetReturnRest(const FTerDialogueActionRequest& Request);
	void HandleReturnRestSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	void FinishReturnRest(bool bSuccess, const FText& Error);
	void ClearReturnRest();
	/** ReturnToTitle: camera fade, then leave to the title map without saving. */
	void HandleReturnToTitle(const FTerDialogueActionRequest& Request);
	void FinishReturnToTitleFade();
	/** The accepted leave went back to Idle: success also does this right before OpenLevel, so check travel next tick. */
	void HandleReturnToTitleLeaveState(FGameplayTag Channel, const FTerLeaveGameStateMessage& Message);
	void ClearReturnToTitle(bool bRestoreView);
	TArray<FGuid> GetWaitRequestIds(FGuid SessionId, bool bRevealOnly = false) const;
	void CompleteWaitRequests(const TArray<FGuid>& RequestIds, bool bSuccess, const FText& Error);
	void RecordTransitionResult(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error);
	void DefinitionLoaded(FGuid RequestId);
	void PresenterLoaded(FGuid RequestId);
	void BeginPhase(bool bReveal);
	void HandleRevealDelayFinished();
	void PollRevealReadiness();
	void HandlePhaseReported(FGuid RequestId, FGuid ReportedPhaseId);
	void HandlePhaseTimeout();
	void BeginActivation();
	void HandleStreamingFinished(FGuid RequestId, ETerWorldStreamingStatus Status);
	void BeginRollback(const FText& Error);
	void PollRollback();
	bool MovePlayer(const FTerEventRole& Role, FText& Error);
	bool ResolveMoveTarget(const FTerEventRole& Role, FTransform& Target, FText& Error) const;
	bool GetDestinationViewLocation(const FTerEventRole& Role, FVector& Location, FText& Error) const;
	bool ApplyPlayerSpatialTransition(const FTransform& Transform, const FVector& PresenterOffset, FText& Error);
	bool IsCurrent(FGuid RequestId) const;
	void Finish(bool bSuccess, FText Error = FText(), bool bAbortPresenter = false);
	void Complete(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error);
	void Cleanup(bool bAbort, bool bDiscardWaits = true);
	UFUNCTION()
	void HandlePresenterDestroyed(AActor* Actor);
	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;
	UPROPERTY(Transient)
	FTerDialogueActionRequest ActiveRequest;
	UPROPERTY(Transient)
	TArray<FTerDialogueActionRequest> WaitRequests;

	struct FTransitionResult
	{
		bool bSuccess = false;
		FText Error;
	};
	TMap<FGuid, FTransitionResult> LastTransitionResults;
	UPROPERTY(Transient)
	TObjectPtr<UTerEventTransitionDefinition> Definition;
	UPROPERTY(Transient)
	TObjectPtr<ATerAreaTransitionPresenter> Presenter;
	TWeakObjectPtr<ATerPlayerController> Player;
	TWeakObjectPtr<APawn> Pawn;
	TSharedPtr<FStreamableHandle> AssetLoad;
	FGameplayMessageListenerHandle TransitionListener;
	FGameplayMessageListenerHandle WaitListener;
	FGameplayMessageListenerHandle MoveListener;
	FGameplayMessageListenerHandle OpenLevelListener;
	FTimerHandle OpenLevelTimer;
	// Travel waits for both the fade and the carry-over auto save (or its timeout).
	FGameplayMessageListenerHandle OpenLevelSaveListener;
	FTimerHandle OpenLevelSaveTimeout;
	FGuid OpenLevelSaveRequestId;
	TSoftObjectPtr<UWorld> PendingOpenLevelMap;
	FString PendingOpenLevelOptions;
	bool bOpenLevelStarted = false;
	bool bOpenLevelFadeDone = false;
	FGameplayMessageListenerHandle SetReturnRestListener;
	FGameplayMessageListenerHandle ReturnRestSaveListener;
	UPROPERTY(Transient)
	FTerDialogueActionRequest ReturnRestRequest;
	FTimerHandle ReturnRestSaveTimeout;
	FGuid ReturnRestSaveRequestId;
	bool bHasReturnRest = false;
	FGameplayMessageListenerHandle ReturnToTitleListener;
	UPROPERTY(Transient)
	FTerDialogueActionRequest ReturnToTitleRequest;
	TWeakObjectPtr<ATerPlayerController> ReturnToTitlePlayer;
	FGameplayMessageListenerHandle ReturnToTitleLeaveListener;
	FTimerHandle ReturnToTitleTimer;
	/** Fading out (request pending) or leave accepted (travel pending); both block another title or level travel. */
	bool bReturnToTitleStarted = false;
	bool bReturnToTitleFading = false;
	FDelegateHandle StreamingHandle;
	FTimerHandle PhaseTimer;
	FTimerHandle RevealDelayTimer;
	FTimerHandle GCWaitTimer;
	FTimerHandle PrepareTimer;
	FGuid PhaseId;
	FGuid StreamingRequestId;
	FGuid PreloadRequestId;
	FTransform OriginalTransform;
	FTransform PlayerSpatialTransition;
	FVector PresenterTranslation = FVector::ZeroVector;
	FText PendingError;
	double RollbackDeadline = 0.0;
	double ActionReceivedAt = 0.0;
	double StreamingDeadline = 0.0;
	bool bWaitingForGC = false;
	bool bRevealDelayElapsed = false;
	bool bUsesVolumeTransition = false;
	EPhase Phase = EPhase::Preparing;
	bool bRegistered = false;
	bool bShuttingDown = false;
	bool bHasRequest = false;
	bool bMoved = false;
	bool bCommitted = false;
};
