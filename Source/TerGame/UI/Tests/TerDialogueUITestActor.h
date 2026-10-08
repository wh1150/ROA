#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "TerDialogueUITestActor.generated.h"

class UStaticMeshComponent;
class UCameraComponent;
class UPointLightComponent;
class UTerDialoguePresentationController;
class UTerDialogueLetterBoxWidget;
class UTerDialogueScriptDataAsset;
class UTerDialoguePlaybackSession;
enum class ETerDialoguePlaybackState : uint8;

/** Place only in L_UITest. Uses the normal compiled-JSON, message and TerUI pipelines. */
UCLASS()
class TERGAME_API ATerDialogueUITestActor : public AActor, public ITerDialogueActionReceiver
{
	GENERATED_BODY()
public:
	ATerDialogueUITestActor();
	virtual void Tick(float DeltaSeconds) override;
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void StartTestDialogue();
	/** Real-time integration pass: left, right, default, timeout and rejected late response. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void RunAutomatedTests();
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void StopTestDialogue();
	/** Named compiled scripts use the normal playback subsystem, not a standalone runner. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void PlayTestDialogue(const FString& DialogueName);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void RunExpandedTests();
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void SubmitQTEInput(bool bSuccess);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void SkipTestDialogue();
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void RunQTEResultTests();
	virtual bool SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest& Request) const override;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* InRunner, bool bCancelled) override;
	UPROPERTY(EditAnywhere, Category="Ter|Dialogue|Test") TSoftObjectPtr<UTerDialogueScriptDataAsset> MainDialogue;
	UPROPERTY(EditAnywhere, Category="Ter|Dialogue|Test") TSoftObjectPtr<UTerDialogueScriptDataAsset> TimeoutDialogue;
	UPROPERTY(EditAnywhere, Category="Ter|Dialogue|Test") TSoftObjectPtr<UTerDialogueScriptDataAsset> ResultDialogue;
	UPROPERTY(EditAnywhere, Category="Ter|Dialogue|Test") TSoftClassPtr<UTerDialogueLetterBoxWidget> LetterBoxClass;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") TObjectPtr<UStaticMeshComponent> Cube;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") TObjectPtr<UStaticMeshComponent> Floor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") FString TestReport;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") bool bSuiteRunning = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") bool bSuitePassed = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") int32 ChecksPassed = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Dialogue|Test") int32 ChecksFailed = 0;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void StartSession(FName Id);
	void ClearSession();
	void ReceiveAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void ReceiveExpandedAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void TickExpandedActions(float DeltaSeconds);
	void ReceiveResultAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void ReceiveSkipAction(FGameplayTag Channel, const struct FTerDialogueActionSkipRequest& Request);
	void TickResultActions(float DeltaSeconds);
	void FinishResultAction(FGuid RequestId, ETerDialogueActionStatus Status, FGameplayTag Outcome, FGuid SkipId = FGuid());
	void LogSessionRelationship(const TCHAR* Phase) const;
	void Check(bool bPassed, const FString& Description);
	UFUNCTION() void HandleLine(const FTerDialogueLineViewData& Line);
	UFUNCTION() void HandleChoices(const FTerDialogueChoiceSetViewData& Choices);
	UFUNCTION() void HandleCompleted();
	UFUNCTION() void HandleFailed(FText Error);
	UFUNCTION() void HandlePlaybackStarted();
	UFUNCTION() void HandlePlaybackFinished(ETerDialoguePlaybackState State, FText Error);
	UPROPERTY(Transient) TObjectPtr<UTerDialoguePlaybackSession> PlaybackSession;
	UPROPERTY(Transient) TObjectPtr<UTerDialogueContext> Context;
	UPROPERTY(Transient) TObjectPtr<UTerDialoguePresentationController> Presentation;
	UPROPERTY(Transient) TObjectPtr<UTerDialogueLetterBoxWidget> Widget;
	FGameplayMessageListenerHandle StartListener;
	FGameplayMessageListenerHandle ActionListener;
	FGameplayMessageListenerHandle LightListener;
	FGameplayMessageListenerHandle CubePayloadListener;
	FGameplayMessageListenerHandle LightPayloadListener;
	FGameplayMessageListenerHandle QTEListener, SkippableCubeListener, SkipListener;
	struct FResultAction
	{
		FGuid SessionId;
		bool bCube = false;
		FVector From, To;
		float Elapsed = 0, Duration = 0;
		int32 Required = 2, Successes = 0, Failures = 0;
	};
	TMap<FGuid, FResultAction> ResultActions;
	// Each concurrent lane owns a request; the receiver never equates lane Runner with root Runner.
	struct FExpandedAction
	{
		FGuid SessionId;
		FName NodeId;
		TWeakObjectPtr<UTerDialogueRunner> LaneRunner;
		FVector From;
		FVector To;
		float Elapsed = 0.f;
		float Duration = 0.f;
		bool bLight = false;
	};
	TMap<FGuid, FExpandedAction> ExpandedActions;
	bool bExpanded = false;
	int32 ExpandedCompleted = 0;
	int32 ExpandedCancelled = 0;
	FVector ExpandedCancelledCubeLocation = FVector::ZeroVector;
	double ExpandedStartedAt = 0;
	double MergeStartedAt = 0;
	TWeakObjectPtr<UTerDialogueRunner> MovingRunner;
	FGuid MovingRequest;
	FName MovingNode;
	FVector MoveFrom;
	FVector MoveTo;
	float MoveElapsed = 0.f;
	float MoveDuration = 0.f;
	float AdvanceElapsed = 0.f;
	bool bMoveWaits = false;
	bool bAutomated = false;
	bool bExpectedTimeout = false;
	bool bTimeoutObserved = false;
	bool bSawChild = false;
	bool bSawNested = false;
	bool bSawChildReturn = false;
	bool bSawRootReturn = false;
	int32 AutoRoute = 0;
	FName Session;
	FTimerHandle SessionTimer;
	bool bCommandLineSmoke = false;
	bool bCommandLineSmokeStarted = false;
	double CommandLineSmokeStartedAt = 0;
};
