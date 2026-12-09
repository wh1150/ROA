#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TerEventReceiverComponent.generated.h"

class UTerEventHostComponent;
class ATerEnemySpawner;
class UTerEventEquipItemOperation;
struct FTerWorldResetMessage;
enum class ETerDialogueActionStatus : uint8;

/** Owns basic event Action dispatch. Other domains register disjoint tags on the same host. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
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
	void HandleSendSignal(FTerDialogueActionRequest Request);
	void HandleItemAction(FTerDialogueActionRequest Request);
	void HandleRefillPotion(FTerDialogueActionRequest Request);
	void HandleRestoreHealth(FTerDialogueActionRequest Request);
	void HandleSpawnerAction(FTerDialogueActionRequest Request);
	void HandleStartBossCombat(FTerDialogueActionRequest Request, const TArray<ATerEnemySpawner*>& Spawners);
	void HandleSpawnStateChanged(ATerEnemySpawner* Spawner, FGuid RequestId);
	void EvaluateSpawnerRequest(FGuid RequestId);
	void ClearSpawnerRequest(FGuid RequestId);
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void ClearAllRequests();
	void ClearEquipItemRequest(FGuid RequestId);
	void FinishRequest(const FTerDialogueActionRequest& Request, ETerDialogueActionStatus Status, FText Error);

	struct FSpawnerObservation
	{
		TWeakObjectPtr<ATerEnemySpawner> Spawner;
		FDelegateHandle StateHandle;
	};

	struct FSpawnerWait
	{
		TArray<FSpawnerObservation> Observations;
		bool bStarting = true;
	};

	TMap<FGuid, FSpawnerWait> SpawnerWaits;

	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UTerEventEquipItemOperation>> EquipItemOperations;

	/** Event host component on the same actor; the owning actor is the registered TargetActor. */
	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	/** RequestId is unique; every operation also checks SessionId. No borrowed payload pointers survive dispatch. */
	UPROPERTY(Transient)
	TMap<FGuid, FTerDialogueActionRequest> ActiveRequests;

	FGameplayMessageListenerHandle SetActiveListener;
	FGameplayMessageListenerHandle EquipItemListener;
	FGameplayMessageListenerHandle AssignQuickBarItemListener;
	FGameplayMessageListenerHandle RefillPotionListener;
	FGameplayMessageListenerHandle RestoreHealthListener;
	FGameplayMessageListenerHandle SpawnListener;
	FGameplayMessageListenerHandle WaitDefeatedListener;
	FGameplayMessageListenerHandle StartBossCombatListener;
	FGameplayMessageListenerHandle SendSignalListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
};
