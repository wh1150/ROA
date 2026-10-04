#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TerDialogueUITestActor.generated.h"

class UStaticMeshComponent;
class UCameraComponent;
class UPointLightComponent;
class UTerDialoguePresentationController;
class UTerDialogueLetterBoxWidget;
class UTerDialogueScriptDataAsset;

/** Place only in L_UITest. Uses the normal compiled-JSON, message and TerUI pipelines. */
UCLASS()
class TERGAME_API ATerDialogueUITestActor : public AActor
{
	GENERATED_BODY()
public:
	ATerDialogueUITestActor();
	virtual void Tick(float DeltaSeconds) override;
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void StartTestDialogue();
	/** Real-time integration pass: left, right, default, timeout and rejected late response. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void RunAutomatedTests();
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Test") void StopTestDialogue();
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
	void Check(bool bPassed, const FString& Description);
	UFUNCTION() void HandleLine(const FTerDialogueLineViewData& Line);
	UFUNCTION() void HandleChoices(const FTerDialogueChoiceSetViewData& Choices);
	UFUNCTION() void HandleCompleted();
	UFUNCTION() void HandleFailed(FText Error);
	UPROPERTY(Transient) TObjectPtr<UTerDialogueContext> Context;
	UPROPERTY(Transient) TObjectPtr<UTerDialoguePresentationController> Presentation;
	UPROPERTY(Transient) TObjectPtr<UTerDialogueLetterBoxWidget> Widget;
	FGameplayMessageListenerHandle StartListener;
	FGameplayMessageListenerHandle ActionListener;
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
};
