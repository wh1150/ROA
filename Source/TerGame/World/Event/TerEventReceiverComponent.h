#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TerEventReceiverComponent.generated.h"

class ATerEventHost;
enum class ETerDialogueActionStatus : uint8;

/** Owns basic event Action dispatch. Other domains register disjoint tags on the same host. */
UCLASS()
class TERGAME_API UTerEventReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventReceiverComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;

	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleSetActive(FTerDialogueActionRequest Request);
	void FinishRequest(const FTerDialogueActionRequest& Request, ETerDialogueActionStatus Status, FText Error);

	UPROPERTY(Transient)
	TObjectPtr<ATerEventHost> Host;

	/** RequestId is unique; every operation also checks SessionId. No borrowed payload pointers survive dispatch. */
	UPROPERTY(Transient)
	TMap<FGuid, FTerDialogueActionRequest> ActiveRequests;

	FGameplayMessageListenerHandle SetActiveListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
