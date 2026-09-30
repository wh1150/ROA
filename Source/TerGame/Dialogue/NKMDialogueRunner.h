#pragma once

#include "CoreMinimal.h"
#include "Dialogue/NKMDialogueContext.h"
#include "UObject/Object.h"
#include "NKMDialogueRunner.generated.h"

class UNKMDialogueScriptDataAsset;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ENKMDialogueRunnerState : uint8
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
struct TERGAME_API FNKMDialogueLineViewData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName SpeakerId;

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
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueChoiceViewData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName ChoiceId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText Label;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueChoiceSetViewData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	TArray<FNKMDialogueChoiceViewData> Choices;
};

USTRUCT()
struct FNKMDialogueRuntimeFrame
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UNKMDialogueScriptDataAsset> Script;

	UPROPERTY()
	FName CurrentNodeId;

	UPROPERTY()
	FName ReturnNodeId;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FNKMDialogueLineReady,
	const FNKMDialogueLineViewData&, Line);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FNKMDialogueChoicesReady,
	const FNKMDialogueChoiceSetViewData&, Choices);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FNKMDialogueCompleted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FNKMDialogueFailed, FText, Error);

/** Executes one Dialogue session and exposes only fully resolved presentation data to UI. */
UCLASS(BlueprintType)
class TERGAME_API UNKMDialogueRunner : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue", meta=(WorldContext="WorldContextObject"))
	static UNKMDialogueRunner* CreateDialogueRunner(UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool StartDialogue(UNKMDialogueScriptDataAsset* Script, UNKMDialogueContext* Context);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool ContinueDialogue();

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool SelectChoice(FName ChoiceId);

	/** Called by an asynchronous Action handler after returning Pending. */
	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool CompletePendingAction(bool bSucceeded, FText Error);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void StopDialogue();

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	ENKMDialogueRunnerState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	const FNKMDialogueLineViewData& GetCurrentLine() const { return CurrentLine; }

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	const FNKMDialogueChoiceSetViewData& GetCurrentChoices() const { return CurrentChoices; }

	UPROPERTY(BlueprintAssignable, Category="NKM|Dialogue")
	FNKMDialogueLineReady OnLineReady;

	UPROPERTY(BlueprintAssignable, Category="NKM|Dialogue")
	FNKMDialogueChoicesReady OnChoicesReady;

	UPROPERTY(BlueprintAssignable, Category="NKM|Dialogue")
	FNKMDialogueCompleted OnDialogueCompleted;

	UPROPERTY(BlueprintAssignable, Category="NKM|Dialogue")
	FNKMDialogueFailed OnDialogueFailed;

	virtual UWorld* GetWorld() const override;

private:
	static constexpr int32 MaxAutomaticTransitions = 256;

	bool AdvanceUntilPresentation();
	const FNKMDialogueNodeData* FindCurrentNode() const;
	bool PresentLine(const FNKMDialogueNodeData& Node);
	bool PresentChoices(const FNKMDialogueNodeData& Node);
	bool EvaluateCondition(const FNKMDialogueCondition& Condition) const;
	bool EnterSubDialogue(const FNKMDialogueNodeData& Node);
	void HandleSubDialogueLoaded();
	void CompleteCurrentFrame();
	void CompleteDialogue();
	bool FailDialogue(const FText& Error);

	UPROPERTY(Transient)
	TObjectPtr<UNKMDialogueContext> RuntimeContext;

	UPROPERTY(Transient)
	TArray<FNKMDialogueRuntimeFrame> Frames;

	UPROPERTY(Transient)
	FNKMDialogueLineViewData CurrentLine;

	UPROPERTY(Transient)
	FNKMDialogueChoiceSetViewData CurrentChoices;

	ENKMDialogueRunnerState State = ENKMDialogueRunnerState::Idle;
	FName PendingNextNodeId;
	FSoftObjectPath PendingSubDialoguePath;
	FName PendingSubDialogueReturnNodeId;
	TSharedPtr<FStreamableHandle> PendingLoadHandle;
};
