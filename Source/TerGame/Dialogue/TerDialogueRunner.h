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
};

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
	Failed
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

	/** Fired after a display is retired, including Stop, loading and Action transitions. */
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
	void ClearPendingTimers();
	void HandleLineTimeout(uint64 ExpectedSession, FName ExpectedNode);
	void HandleActionTimeout(FGuid ExpectedRequest);
	void CompleteCurrentFrame();
	void CompleteDialogue();
	bool FailDialogue(const FText& Error);

	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueContext> RuntimeContext;

	UPROPERTY(Transient)
	TArray<FTerDialogueRuntimeFrame> Frames;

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
	FGuid PendingActionRequestId;
	uint64 SessionGeneration = 0;
	bool bAdvancing = false;
	bool bAdvanceRequested = false;
	bool bDispatchingLegacyAction = false;
	bool bPendingMessageAction = false;
	bool bRestoringSnapshot = false;
};
