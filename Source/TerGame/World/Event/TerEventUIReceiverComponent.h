#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Player/TerPopupMessages.h"
#include "TerEventUIReceiverComponent.generated.h"

class UTerEventHostComponent;
class ATerPlayerController;
struct FTerWorldResetMessage;

USTRUCT()
struct FTerEventPopupOperation
{
	GENERATED_BODY()

	UPROPERTY()
	FTerDialogueActionRequest Request;

	UPROPERTY()
	FTerPopupPresentationMessage Presentation;

	bool bDispatching = true;
	bool bAcknowledged = false;
};

/** Generic popup presentation and completion; widgets own all visual/input behavior. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventUIReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventUIReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	/** ShowHint is fire and forget: send the hint message and complete at once (both wait policies). */
	void HandleShowHint(const FTerDialogueActionRequest& Request);
	void HandleFeatureLock(const FTerDialogueActionRequest& Request);
	void HandleDeathOutcome(const FTerDialogueActionRequest& Request);
	/** Profile.Unlock waits for the profile slot write; cancellation only stops tracking (the write may still land). */
	void HandleProfileUnlock(const FTerDialogueActionRequest& Request);
	void HandleProfileUnlockCompleted(FGuid RequestId, bool bSuccess);
	void UnbindPlayerIfIdle(ATerPlayerController* Player);
	void HandleAcknowledged(FGameplayTag Channel, const FTerPopupResponseMessage& Message);
	void HandleClosed(FGameplayTag Channel, const FTerPopupResponseMessage& Message);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void Cleanup(FGuid RequestId);
	void ClearAll();
	void Finish(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error = FText());
	bool Matches(const FTerPopupResponseMessage& Message) const;

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	TMap<FGuid, FTerEventPopupOperation> Operations;

	UPROPERTY(Transient)
	TMap<FGuid, FTerDialogueActionRequest> PendingUnlocks;

	FGameplayMessageListenerHandle ActionListener;
	FGameplayMessageListenerHandle HintActionListener;
	FGameplayMessageListenerHandle FeatureLockListener;
	FGameplayMessageListenerHandle FeatureUnlockListener;
	FGameplayMessageListenerHandle DeathOutcomeListener;
	FGameplayMessageListenerHandle ProfileUnlockListener;
	FGameplayMessageListenerHandle AckListener;
	FGameplayMessageListenerHandle ClosedListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
