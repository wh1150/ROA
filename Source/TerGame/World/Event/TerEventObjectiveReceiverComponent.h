#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "World/Objective/TerObjectiveSignal.h"
#include "TerEventObjectiveReceiverComponent.generated.h"

class UTerEventHostComponent;
struct FTerWorldResetMessage;

USTRUCT()
struct FTerEventObjectiveOperation
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	FTerObjectiveChangedMessage Snapshot;

	UPROPERTY()
	TObjectPtr<UTerObjectiveSignalObserver> Observer;
};

/** Counts reusable player signals; contains no training-specific policy or quest persistence. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventObjectiveReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventObjectiveReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleSnapshotRequest(FGameplayTag Channel, const FTerObjectiveRequestMessage& Message);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void CountSignal(FGuid RequestId);
	void Publish(const FTerObjectiveChangedMessage& Snapshot);
	void Cleanup(FGuid RequestId);
	void ClearAll();
	void Complete(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error = FText());

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventObjectiveOperation> Operations;

	FGameplayMessageListenerHandle ActionListener;
	FGameplayMessageListenerHandle SnapshotListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
