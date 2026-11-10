#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialoguePlaybackPolicy.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerDialoguePlaybackSubsystem.generated.h"

class UTerDialoguePlaybackSubsystem;
class UTerUIManagerSubsystem;
class APlayerController;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueActionSkipRequest
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) TObjectPtr<UWorld> World;
	UPROPERTY(BlueprintReadOnly) FGuid SessionId;
	UPROPERTY(BlueprintReadOnly) FGuid RequestId;
	UPROPERTY(BlueprintReadOnly) FGuid SkipRequestId;
	UPROPERTY(BlueprintReadOnly) TObjectPtr<UObject> CompletionOwner;
};

UENUM(BlueprintType)
enum class ETerDialoguePlaybackState : uint8
{
	Preparing,
	Running,
	Completed,
	Failed,
	Cancelled
};

/** Message requests must identify their world. Direct PlayDialogue calls may omit it. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialoguePlayRequest
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<UWorld> World;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") FGuid RequestId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TSoftObjectPtr<UTerDialogueScriptDataAsset> Script;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<UTerDialoguePlaybackPolicy> Policy;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<UTerDialogueContext> Context;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<AActor> TargetActor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<APlayerController> Player;
	/** Experience Action or other owner can cancel all its sessions using StopDialoguesForOwner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<UObject> Owner;
	/** Development convenience only. Game providers should be supplied through Context. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") bool bCreateDefaultProviders = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueStopRequest
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") TObjectPtr<UWorld> World;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") FGuid RequestId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialoguePlaybackEvent
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") TObjectPtr<UWorld> World;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FGuid RequestId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") ETerDialoguePlaybackState State = ETerDialoguePlaybackState::Preparing;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FText Error;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerDialoguePlaybackStarted);

/** Local subtitle contract. Show replaces the display; Clear applies only to its session/display. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueSubtitleMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	TObjectPtr<UWorld> World;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	TObjectPtr<APlayerController> Player;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	FGuid SessionId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	FGuid PresentationId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	FText SpeakerDisplayName;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	FText Text;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue|Subtitle")
	float MinimumDisplaySeconds = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerDialoguePlaybackFinished, ETerDialoguePlaybackState, State, FText, Error);

/** Retain this handle to inspect terminal results. The manager retains active sessions only. */
UCLASS(BlueprintType)
class TERGAME_API UTerDialoguePlaybackSession : public UObject
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Dialogue|Skip") bool RequestSkip(bool bExplicitInput = true);
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FGuid RequestId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") ETerDialoguePlaybackState State = ETerDialoguePlaybackState::Preparing;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FText Error;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") TObjectPtr<UTerDialoguePresentationController> Presentation;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") TObjectPtr<UTerDialogueLetterBoxWidget> Widget;
	/** Emitted after preparation, before the runner's first node, so callers can bind flow events. */
	UPROPERTY(BlueprintAssignable, Category="Dialogue") FTerDialoguePlaybackStarted OnStarted;
	UPROPERTY(BlueprintAssignable, Category="Dialogue") FTerDialoguePlaybackFinished OnFinished;
	virtual UWorld* GetWorld() const override;
private:
	friend class UTerDialoguePlaybackSubsystem;
	UFUNCTION() void HandleCompleted();
	UFUNCTION() void HandleFailed(FText InError);
	UFUNCTION()
	void HandlePresentationChanged(const FTerDialoguePresentationState& InPresentation);
	void ClearPublishedSubtitle();
	bool bSubtitlesEnabled = false;
	FGuid PublishedSubtitleId;
	UPROPERTY(Transient) FTerDialoguePlayRequest Request;
	UPROPERTY(Transient) TObjectPtr<UTerDialogueScriptDataAsset> LoadedScript;
	UPROPERTY(Transient) TSubclassOf<UTerDialogueLetterBoxWidget> LoadedWidgetClass;
	TWeakObjectPtr<UTerUIManagerSubsystem> UIManager;
	bool bHUDSuppressionPublished = false;
	TSharedPtr<FStreamableHandle> LoadHandle;
	FTimerHandle PreparationTimer;
	double PreparationDeadline = 0.0;
	uint64 Sequence = 0;
	bool bUIValidated = false;
	bool bUILoadRequested = false;
	struct FPreparedReceiver
	{
		TWeakObjectPtr<UObject> Receiver;
		uint64 Generation = 0;
		ETerDialogueReceiverPreparation State = ETerDialogueReceiverPreparation::Pending;
	};
	TArray<FPreparedReceiver> PreparedReceivers;
	UPROPERTY(Transient) TArray<FTerDialogueActionRequest> DispatchedRequests;
};

/** World-scoped playback entry point; owns a root runner and its structured concurrent lanes. */
UCLASS()
class TERGAME_API UTerDialoguePlaybackSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Skip") bool RequestSkip(FGuid SessionId, bool bExplicitInput = true);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Receiver")
	bool CompleteReceiverActionWithResult(UObject* Receiver, const FTerDialogueActionCompletion& Completion);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void OnWorldEndPlay(UWorld& InWorld) override;
	/** Always deferred until at least the next tick, allowing callers to bind OnStarted/OnFinished. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	UTerDialoguePlaybackSession* PlayDialogue(const FTerDialoguePlayRequest& Request);
	/** Clears current event Timed Line text/audio for this player; does not skip graph Actions. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	void ClearEventLinesForPlayer(APlayerController* Player);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue") bool StopDialogue(FGuid RequestId);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue") void StopDialoguesForOwner(UObject* Owner);
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue") UTerDialoguePlaybackSession* FindSession(FGuid RequestId) const;
	/** Registration declares readiness, not a message listener. The receiver owns its actual listener. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Receiver")
	bool RegisterReadyReceiver(UObject* Receiver, AActor* TargetActor, const FGameplayTagContainer& Actions);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Receiver") void UnregisterReceiver(UObject* Receiver);
	/** Only the pending receiver can acknowledge its preparation. Late callbacks return false. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Receiver")
	bool CompleteReceiverPreparation(FGuid SessionId, UObject* Receiver, bool bSucceeded, FText Error);
	/** Ownership-validated completion for both waiting and fire-and-forget actions. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Receiver")
	bool CompleteReceiverAction(FGuid SessionId, FGuid RequestId, UObject* Receiver, bool bSucceeded, FText Error);
protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
private:
	friend class UTerDialoguePlaybackSession;
	struct FReadyReceiver
	{
		TWeakObjectPtr<UObject> Receiver;
		TWeakObjectPtr<AActor> Target;
		FGameplayTagContainer Actions;
		uint64 Generation = 0;
	};
	bool PrepareAction(FGuid SessionId, FTerDialogueActionRequest& Request, FText& Error);
	bool ApplyUIVisibility(FGuid SessionId, bool bVisible, FText& Error);
	void ActionSettled(FGuid SessionId, FGuid RequestId);
	void RegisterRequestListeners();
	void BeginPreparation(FGuid RequestId);
	void TryStart(FGuid RequestId);
	void Finish(UTerDialoguePlaybackSession* Session, ETerDialoguePlaybackState State, FText Error = FText());
	void StopAll();
	void ReceivePlay(FGameplayTag Channel, const FTerDialoguePlayRequest& Request);
	void ReceiveStop(FGameplayTag Channel, const FTerDialogueStopRequest& Request);
	UPROPERTY(Transient) TMap<FGuid, TObjectPtr<UTerDialoguePlaybackSession>> Sessions;
	TArray<FReadyReceiver> Receivers;
	/** Never reuse an ID in this world; late load callbacks must not match a later session. */
	TSet<FGuid> UsedRequestIds;
	FGameplayMessageListenerHandle PlayListener;
	FGameplayMessageListenerHandle StopListener;
	bool bShuttingDown = false;
	uint64 NextSequence = 0;
	uint64 NextReceiverGeneration = 0;
	struct FPendingSkip { FGuid SessionId; FGuid SkipId; double Deadline = 0; };
	TMap<FGuid, FPendingSkip> PendingSkips;
};
