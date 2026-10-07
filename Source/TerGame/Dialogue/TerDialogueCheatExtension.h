#pragma once

#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/CheatManager.h"
#include "TerDialogueCheatExtension.generated.h"

class UTerDialoguePresentationController;
class UTerDialogueLetterBoxWidget;
class UStringTable;
class UTerUIManagerSubsystem;
class UTerDialoguePlaybackSession;
enum class ETerDialoguePlaybackState : uint8;

/** Local, development-only console playback; does not replace the project's PlayerController. */
UCLASS()
class TERGAME_API UTerDialogueCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()
public:
	/** TerDialoguePlay [compiled /Game/... Script asset]. Empty uses NewDialogue. */
	UFUNCTION(Exec)
	void TerDialoguePlay(const FString& ScriptPath);
	/** Transient two-choice demo, each route waits for a one-second test Action. */
	UFUNCTION(Exec)
	void TerDialogueTestChoices();
	/** L_UITest only: authored all-node demo with world cube message receivers. */
	UFUNCTION(Exec) void TerDialogueTestAll();
	UFUNCTION(Exec) void TerDialogueTestAllAuto();
	/** L_UITest: automated Delay/Fork/Parallel/Join/Merge/UI visibility scenario. */
	UFUNCTION(Exec) void TerDialogueTestExpandedAuto();
	UFUNCTION(Exec) void TerDialogueSkip();
	UFUNCTION(Exec) void TerDialogueQTEInput(bool bSuccess);
	UFUNCTION(Exec) void TerDialogueTestQTEAuto();
	UFUNCTION(Exec)
	void TerDialogueStop();
	UFUNCTION(Exec)
	void TerDialogueNext();
	UFUNCTION(Exec)
	void TerDialogueChoose(FName ChoiceId);
	UFUNCTION(Exec)
	void TerDialogueStatus();
	virtual void RemovedFromCheatManager_Implementation() override;
	virtual void BeginDestroy() override;
private:
	void HandleLoaded(uint64 ExpectedGeneration);
	void Cleanup();
	UTerDialogueScriptDataAsset* CreateChoiceTestScript();
	void CompleteChoiceTestAction(uint64 ExpectedGeneration, FGuid RequestId);
	UFUNCTION() void HandlePlaybackStarted();
	UFUNCTION() void HandlePlaybackFinished(ETerDialoguePlaybackState State, FText Error);
	UFUNCTION()
	void HandleLine(const FTerDialogueLineViewData& Line);
	UFUNCTION()
	void HandleChoices(const FTerDialogueChoiceSetViewData& Choices);
	UFUNCTION()
	void HandleCompleted();
	UFUNCTION()
	void HandleFailed(FText Error);
	UFUNCTION()
	void HandleVoiceFailed(FGuid PresentationId, FText Error);
	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePlaybackSession> PlaybackSession;
	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueContext> Context;
	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePresentationController> Presentation;
	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueLetterBoxWidget> Widget;
	TWeakObjectPtr<UTerUIManagerSubsystem> PresentationUIManager;
	UPROPERTY(Transient)
	TObjectPtr<UStringTable> ChoiceTestTable;
	FName ChoiceTestTableId;
	FGameplayMessageListenerHandle ChoiceTestListener;
	FTimerHandle ChoiceTestActionTimer;
	bool bChoiceTest = false;
	TSharedPtr<FStreamableHandle> LoadHandle;
	FSoftObjectPath PendingScript;
	uint64 Generation = 0;
};
