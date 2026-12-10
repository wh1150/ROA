#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerEventObjectiveReceiverComponent.generated.h"

class UTerEventHostComponent;
class UTerObjectiveTrackerComponent;

/** Adapts Objective Actions and owns only the pending Check requests. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventObjectiveReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventObjectiveReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	bool IsReceiverReady() const;
	void ShutdownReceiver();
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleObjectiveCompleted(FName ObjectiveId);
	void Finish(FTerDialogueActionRequest Request, bool bSuccess, FGameplayTag Outcome = FGameplayTag(), const FText& Error = FText());
	void StopObserving();

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerDialogueActionRequest> PendingChecks;

	TWeakObjectPtr<UTerObjectiveTrackerComponent> ObservedTracker;
	FDelegateHandle CompletedHandle;
	FGameplayMessageListenerHandle IssueListener;
	FGameplayMessageListenerHandle CheckListener;
	FGameplayMessageListenerHandle CompleteListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
