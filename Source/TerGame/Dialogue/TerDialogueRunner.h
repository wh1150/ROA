#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueContext.h"
#include "UObject/Object.h"
#include "TerDialogueRunner.generated.h"

class UTerDialogueScriptDataAsset;
struct FStreamableHandle;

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

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool ContinueDialogue();

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool SelectChoice(FName ChoiceId);

	/** Called by an asynchronous Action handler after returning Pending. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool CompletePendingAction(bool bSucceeded, FText Error);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void StopDialogue();

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	ETerDialogueRunnerState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	const FTerDialogueLineViewData& GetCurrentLine() const { return CurrentLine; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	const FTerDialogueChoiceSetViewData& GetCurrentChoices() const { return CurrentChoices; }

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
	bool EvaluateCondition(const FTerDialogueCondition& Condition) const;
	bool EnterSubDialogue(const FTerDialogueNodeData& Node);
	void HandleSubDialogueLoaded();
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

	ETerDialogueRunnerState State = ETerDialogueRunnerState::Idle;
	FName PendingNextNodeId;
	FSoftObjectPath PendingSubDialoguePath;
	FName PendingSubDialogueReturnNodeId;
	TSharedPtr<FStreamableHandle> PendingLoadHandle;
};
