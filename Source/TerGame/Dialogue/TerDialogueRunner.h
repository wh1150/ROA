#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueContext.h"
#include "Dialogue/TerDialogueSnapshot.h"
#include "UObject/Object.h"
#include "TimerManager.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerDialogueRunner.generated.h"

class UTerDialogueScriptDataAsset;
class UTerDialogueRunner;
struct FStreamableHandle;

/** A local message request. Exactly one gameplay receiver owns completion. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueActionRequest
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGuid RequestId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName NodeId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TObjectPtr<AActor> TargetActor;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TArray<FTerDialogueMetadataValue> Parameters;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	bool bWaitForCompletion = false;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FGameplayTag ActionTag;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FGuid SessionId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") TObjectPtr<UObject> CompletionOwner;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") FInstancedStruct Payload;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") int32 PayloadVersion = 0;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") bool bAllowSkip = false;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue") bool bSkipFireAndForget = false;
	UPROPERTY() uint64 ReceiverGeneration = 0;
};

DECLARE_DELEGATE_RetVal_TwoParams(bool, FTerDialoguePrepareAction, FTerDialogueActionRequest&, FText&);
DECLARE_MULTICAST_DELEGATE_OneParam(FTerDialogueActionSettled, FGuid);
DECLARE_MULTICAST_DELEGATE_OneParam(FTerDialogueActionCancelled, FGuid);
DECLARE_DELEGATE_TwoParams(FTerDialogueLaneFinished, bool, FText);
DECLARE_DELEGATE_RetVal_TwoParams(bool, FTerDialogueSkipAction, UTerDialogueRunner*, bool);
DECLARE_DELEGATE_RetVal_TwoParams(bool, FTerDialogueApplyUIVisibility, bool, FText&);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDialogueUIVisibilityChanged, bool, bVisible);

UENUM(BlueprintType)
enum class ETerDialogueRunnerState : uint8
{
	Idle,
	Loading,
	WaitingForContinue,
	WaitingForChoice,
	WaitingForAction,
	Completed,
	Stopped,
	Failed,
	WaitingForDelay,
	WaitingForJoin,
	WaitingForLineEnd
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueLineViewData
{
	GENERATED_BODY()

	/** Identifies this display, not just the node (loops and restores get a new ID). */
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGuid PresentationId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName DialogueId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FTerDialoguePresentation Presentation;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TArray<FTerDialogueMetadataValue> PresentationData;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName SpeakerId;
	/** Localized speaker label; falls back to SpeakerId when no display name is configured. */
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText SpeakerDisplayName;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText Content;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGameplayTag EmotionTag;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGameplayTag PresentationCueTag;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FSoftObjectPath VoiceAsset;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	float MinimumDisplaySeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	ETerDialogueAdvancePolicy AdvancePolicy = ETerDialogueAdvancePolicy::Manual;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	bool bContinueImmediately = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueChoiceViewData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName ChoiceId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText Label;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueChoiceSetViewData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGuid PresentationId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName DialogueId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FTerDialoguePresentation Presentation;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TArray<FTerDialogueChoiceViewData> Choices;
};

USTRUCT()
struct FTerDialogueRuntimeFrame
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTerDialogueScriptDataAsset> Script;

	UPROPERTY()
	FName CurrentNodeId;

	UPROPERTY()
	FName ReturnNodeId;
	UPROPERTY()
	bool bUIVisible = true;
	UPROPERTY() TMap<FName, FTerDialogueStoredActionResult> Results;
	TSet<FName> ProducedResultKeys;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FTerDialogueLineReady,
	const FTerDialogueLineViewData&, Line);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FTerDialogueChoicesReady,
	const FTerDialogueChoiceSetViewData&, Choices);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerDialogueCompleted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDialogueFailed, FText, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDialoguePresentationInvalidated, FGuid, PresentationId);

/** Executes one Dialogue session and exposes only fully resolved presentation data to UI. */
UCLASS(BlueprintType)
class TERGAME_API UTerDialogueRunner : public UObject
{
	GENERATED_BODY()

public:
	/** Native manager hooks. Standalone runners preserve the legacy listener contract. */
	FTerDialoguePrepareAction PrepareMessageAction;
	FTerDialogueSkipAction SkipActions;
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Skip") bool RequestActionSkip(bool bExplicitInput = true);
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue|Result") bool GetActionResult(FName Key, FTerDialogueStoredActionResult& Result) const;
	bool CompleteActionWithResult(const FTerDialogueActionCompletion& Completion);
	bool IsSkipScopeActive() const;
	FTerDialogueActionSettled OnMessageActionSettled;
	FTerDialogueActionCancelled OnMessageActionCancelled;
	/** Managed UI adapter runs before publishing the visibility event; failures stop flow. */
	FTerDialogueApplyUIVisibility ApplyUIVisibility;
	/** Native correlation for presentation caches across reuse of this runner. */
	uint64 GetSessionGeneration() const { return SessionGeneration; }
	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialogueUIVisibilityChanged OnUIVisibilityChanged;
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	bool IsUIVisible() const;
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue", meta=(WorldContext="WorldContextObject"))
	static UTerDialogueRunner* CreateDialogueRunner(UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool StartDialogue(UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context);

	/** Capture only a stable Line/Choice. Running Actions and loads are not replayable checkpoints. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Save")
	bool CaptureSnapshot(FTerDialogueSnapshot& OutSnapshot, FText& OutError) const;

	/** True means restored or async load accepted. Existing Line/Choices/Failed events report completion. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Save")
	bool RestoreSnapshot(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& OutError);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool ContinueDialogue();

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool SelectChoice(FName ChoiceId);

	/** Compatibility entry point, accepted only during synchronous legacy handler dispatch. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue", meta=(DeprecatedFunction, DeprecationMessage="Capture GetPendingActionRequestId and call CompleteAction for asynchronous completion."))
	bool CompletePendingAction(bool bSucceeded, FText Error);

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	FGuid GetPendingActionRequestId() const { return PendingActionRequestId; }

	/** Completion is correlated with this dispatch, including legacy handlers. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool CompleteAction(FGuid RequestId, bool bSucceeded, FText Error);

	/** Complete only the matching message request; stale/duplicate responses are rejected. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool CompleteMessageAction(FGuid RequestId, bool bSucceeded, FText Error);

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	bool CanContinue() const;

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void StopDialogue();

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	ETerDialogueRunnerState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	const FTerDialogueLineViewData& GetCurrentLine() const { return CurrentLine; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	const FTerDialogueChoiceSetViewData& GetCurrentChoices() const { return CurrentChoices; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	FGuid GetCurrentPresentationId() const;

	/** Retire a Timed Line without skipping the current Action or advancing its graph cursor. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool ClearTimedLine();

	/** Fired when a display expires, is replaced/cleared, or its session terminates. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialoguePresentationInvalidated OnPresentationInvalidated;

	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialogueLineReady OnLineReady;

	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialogueChoicesReady OnChoicesReady;

	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialogueCompleted OnDialogueCompleted;

	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue")
	FTerDialogueFailed OnDialogueFailed;

	virtual UWorld* GetWorld() const override;

private:
	static constexpr int32 MaxAutomaticTransitions = 256;

	bool AdvanceUntilPresentation();
	const FTerDialogueNodeData* FindCurrentNode() const;
	bool PresentLine(const FTerDialogueNodeData& Node);
	bool PresentChoices(const FTerDialogueNodeData& Node);
	bool BuildLineView(const FTerDialogueNodeData& Node, const UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context, FTerDialogueLineViewData& View, FText& Error) const;
	bool BuildChoiceView(const FTerDialogueNodeData& Node, const UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context, FTerDialogueChoiceSetViewData& View, FText& Error) const;
	void InvalidatePresentation();
	bool PublishLine(const FTerDialogueLineViewData& View, FName NextNodeId);
	void PublishChoices(const FTerDialogueChoiceSetViewData& View);
	bool EvaluateCondition(const FTerDialogueCondition& Condition) const;
	bool EnterSubDialogue(const FTerDialogueNodeData& Node);
	void HandleSubDialogueLoaded(uint64 ExpectedSession);
	void HandleSnapshotLoaded(uint64 ExpectedSession);
	bool ApplySnapshot(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& OutError);
	bool ValidateSnapshotContext(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& OutError) const;
	bool PushSubDialogue(UTerDialogueScriptDataAsset* Script, FName ReturnNodeId);
	bool DispatchMessageAction(const FTerDialogueNodeData& Node);
	void ClearPendingTimers(bool bIncludeLine = true);
	void HandleLineTimeout(uint64 ExpectedSession, FGuid ExpectedPresentation);
	void HandleDelayTimeout(uint64 ExpectedSession, FName ExpectedNode);
	bool IsCinematicOnly() const;
	bool PublishUIVisibility();
	bool BeginParallel(const FTerDialogueNodeData& Node);
	void LaneFinished(FGuid Group, int32 Lane, bool bSucceeded, FText Error);
	void ResolveParallel();
	void CancelParallel();
	void CancelDispatchedActions();
	void HandleActionTimeout(FGuid ExpectedRequest);
	void CompleteCurrentFrame();
	void CompleteDialogue();
	bool FailDialogue(const FText& Error);

	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueContext> RuntimeContext;

	UPROPERTY(Transient)
	TArray<FTerDialogueRuntimeFrame> Frames;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerDialogueRunner>> ParallelRunners;
	TArray<bool> FinishedLanes;
	TArray<FGuid> DispatchedActionIds;
	UPROPERTY(Transient) TMap<FName, FTerDialogueStoredActionResult> CompletedLaneResults;
	TArray<FName> ParallelLaneNames;
	int32 WinningLane = INDEX_NONE;
	FTerDialogueLaneFinished OnLaneFinished;
	FGuid ParallelGroup;
	FName LaneBoundary;
	int32 LaneFrameDepth = 0;
	int32 ParallelDepth = 0;
	TWeakObjectPtr<UTerDialogueRunner> ParallelRoot;
	int32 ActiveParallelLanes = 0;
	bool bStartingParallel = false;
	bool bMergeFirst = false;
	FText ParallelError;

	UPROPERTY(Transient)
	FTerDialogueLineViewData CurrentLine;

	UPROPERTY(Transient)
	FTerDialogueChoiceSetViewData CurrentChoices;

	UPROPERTY(Transient)
	FTerDialogueSnapshot PendingSnapshot;

	ETerDialogueRunnerState State = ETerDialogueRunnerState::Idle;
	FName PendingNextNodeId;
	FSoftObjectPath PendingSubDialoguePath;
	FName PendingSubDialogueReturnNodeId;
	TSharedPtr<FStreamableHandle> PendingLoadHandle;
	FTimerHandle LineTimer;
	FTimerHandle ActionTimer;
	FTimerHandle DelayTimer;
	FGuid PendingActionRequestId;
	uint64 SessionGeneration = 0;
	bool bAdvancing = false;
	bool bAdvanceRequested = false;
	bool bLinePresentationSuppressed = false;
	bool bDispatchingLegacyAction = false;
	bool bPendingMessageAction = false;
	bool bRestoringSnapshot = false;
};
