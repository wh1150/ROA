#include "World/Event/TerEventReceiverComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Boss/TerBossAIController.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventActivatable.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventPlayerDetection.h"
#include "World/Event/TerEventRefillPotionPayload.h"
#include "World/Event/TerEventRestoreHealthPayload.h"
#include "World/Event/TerEventSignal.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventEquipItem.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventReceiverComponent::UTerEventReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(Owner) || !Owner->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
		return;
	}

	Host = UTerEventHostComponent::FindHostComponent(Owner);
	if (!IsValid(Host))
	{
		UE_LOG(LogTer, Warning, TEXT("Event Receiver %s: the actor has no event host component."), *GetPathName());
		return;
	}

	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!IsValid(Messages) || !IsValid(Playback))
	{
		UE_LOG(LogTer, Warning, TEXT("Event Receiver %s: message or Dialogue subsystem unavailable."), *GetPathName());
		return;
	}

	SetActiveListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_SetActive, this, &ThisClass::HandleAction);
	SpawnListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_Spawn, this, &ThisClass::HandleAction);
	WaitDefeatedListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_WaitDefeated, this, &ThisClass::HandleAction);
	StartBossCombatListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_StartBossCombat, this, &ThisClass::HandleAction);
	SendSignalListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_SendSignal, this, &ThisClass::HandleAction);
	ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
		TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	FGameplayTagContainer Actions;
	EquipItemListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_EquipItem, this, &ThisClass::HandleAction);
	AssignQuickBarItemListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_AssignQuickBarItem, this, &ThisClass::HandleAction);
	RefillPotionListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_RefillPotion, this, &ThisClass::HandleAction);
	RestoreHealthListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_RestoreHealth, this, &ThisClass::HandleAction);
	Actions.AddTag(TerEventTags::Action_EquipItem);
	Actions.AddTag(TerEventTags::Action_AssignQuickBarItem);
	Actions.AddTag(TerEventTags::Action_RefillPotion);
	Actions.AddTag(TerEventTags::Action_RestoreHealth);
	Actions.AddTag(TerEventTags::Action_SetActive);
	Actions.AddTag(TerEventTags::Action_Spawn);
	Actions.AddTag(TerEventTags::Action_WaitDefeated);
	Actions.AddTag(TerEventTags::Action_StartBossCombat);
	Actions.AddTag(TerEventTags::Action_SendSignal);
	bRegistered = Playback->RegisterReadyReceiver(this, Owner, Actions);
	if (!bRegistered)
	{
		SetActiveListener.Unregister();
		EquipItemListener.Unregister();
		AssignQuickBarItemListener.Unregister();
		RefillPotionListener.Unregister();
		RestoreHealthListener.Unregister();
		SpawnListener.Unregister();
		WaitDefeatedListener.Unregister();
		StartBossCombatListener.Unregister();
		SendSignalListener.Unregister();
		ResetListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Event Receiver %s: ready registration failed."), *GetPathName());
		return;
	}

	Host->NotifyReceiverReady();
}

void UTerEventReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventReceiverComponent::ShutdownReceiver()
{
	if (bShuttingDown)
	{
		return;
	}
	bShuttingDown = true;
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
			{
				// The host normally stops first. This also handles independent component removal.
				Playback->StopDialoguesForOwner(Host.Get());
				Playback->UnregisterReceiver(this);
			}
		}
	}
	bRegistered = false;
	SetActiveListener.Unregister();
	EquipItemListener.Unregister();
	AssignQuickBarItemListener.Unregister();
	RefillPotionListener.Unregister();
	RestoreHealthListener.Unregister();
	SpawnListener.Unregister();
	WaitDefeatedListener.Unregister();
	StartBossCombatListener.Unregister();
	SendSignalListener.Unregister();
	ResetListener.Unregister();
	ClearAllRequests();
	Host = nullptr;
}

void UTerEventReceiverComponent::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld())
	{
		// The host stops its managed session. Also clear Forget waits from already-finished sessions.
		ClearAllRequests();
	}
}

void UTerEventReceiverComponent::ClearAllRequests()
{
	TArray<FGuid> PendingIds;
	EquipItemOperations.GetKeys(PendingIds);
	for (const FGuid& RequestId : PendingIds)
	{
		ClearEquipItemRequest(RequestId);
	}
	SpawnerWaits.GetKeys(PendingIds);
	for (const FGuid& RequestId : PendingIds)
	{
		ClearSpawnerRequest(RequestId);
	}
	ActiveRequests.Reset();
}

bool UTerEventReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

void UTerEventReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	const AActor* Owner = GetOwner();
	if (!IsReceiverReady() || !IsValid(Host) || !IsValid(Owner) || !Owner->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != Owner
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId)
		|| Channel != Request.ActionTag || ActiveRequests.Contains(Request.RequestId))
	{
		UE_LOG(LogTer, Verbose, TEXT("Event Receiver %s: dropped action %s, session %s, request %s (ownership, readiness or duplicate mismatch)."),
			*GetPathName(), *Request.ActionTag.ToString(), *Request.SessionId.ToString(), *Request.RequestId.ToString());
		return;
	}

	ActiveRequests.Add(Request.RequestId, Request);
	if (Request.ActionTag == TerEventTags::Action_SetActive)
	{
		HandleSetActive(Request);
	}
	else if (Request.ActionTag == TerEventTags::Action_EquipItem || Request.ActionTag == TerEventTags::Action_AssignQuickBarItem)
	{
		HandleItemAction(Request);
	}
	else if (Request.ActionTag == TerEventTags::Action_RefillPotion)
	{
		HandleRefillPotion(Request);
	}
	else if (Request.ActionTag == TerEventTags::Action_RestoreHealth)
	{
		HandleRestoreHealth(Request);
	}
	else if (Request.ActionTag == TerEventTags::Action_SendSignal)
	{
		HandleSendSignal(Request);
	}
	else
	{
		HandleSpawnerAction(Request);
	}
}

void UTerEventReceiverComponent::HandleItemAction(FTerDialogueActionRequest Request)
{
	const bool bEquip = Request.ActionTag == TerEventTags::Action_EquipItem;
	const FTerEventEquipItemPayload* EquipPayload = bEquip && Request.PayloadVersion == 2
		? Request.Payload.GetPtr<FTerEventEquipItemPayload>() : nullptr;
	const FTerEventAssignQuickBarItemPayload* QuickBarPayload = !bEquip && Request.PayloadVersion == 1
		? Request.Payload.GetPtr<FTerEventAssignQuickBarItemPayload>() : nullptr;
	if (!EquipPayload && !QuickBarPayload)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(bEquip ? TEXT("EquipItem requires FTerEventEquipItemPayload version 2.")
				: TEXT("AssignQuickBarItem requires FTerEventAssignQuickBarItemPayload version 1.")));
		return;
	}
	// A Forget invocation could still be loading when the session releases, so its grant would depend on residency.
	if (!Request.bWaitForCompletion)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(bEquip ? TEXT("EquipItem requires WaitForCompletion.")
				: TEXT("AssignQuickBarItem requires WaitForCompletion.")));
		return;
	}
	UTerEventEquipItemOperation* Operation = NewObject<UTerEventEquipItemOperation>(this);
	EquipItemOperations.Add(Request.RequestId, Operation);
	APawn* Player = Host->GetSessionPlayerPawn(Request.SessionId);
	auto Completion = [WeakThis = TWeakObjectPtr<UTerEventReceiverComponent>(this),
		Id = Request.RequestId, SessionId = Request.SessionId](bool bSuccess, FText Error)
	{
		UTerEventReceiverComponent* Receiver = WeakThis.Get();
		if (!Receiver || Receiver->bShuttingDown)
		{
			return;
		}
		const FTerDialogueActionRequest* Stored = Receiver->ActiveRequests.Find(Id);
		if (!Stored || Stored->SessionId != SessionId)
		{
			return;
		}
		const FTerDialogueActionRequest Copy = *Stored;
		Receiver->FinishRequest(Copy,
			bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed, Error);
	};
	if (EquipPayload)
	{
		Operation->Start(GetOwner(), Player, *EquipPayload, MoveTemp(Completion));
	}
	else
	{
		Operation->Start(GetOwner(), Player, *QuickBarPayload, MoveTemp(Completion));
	}
}

void UTerEventReceiverComponent::HandleRefillPotion(FTerDialogueActionRequest Request)
{
	if (Request.PayloadVersion != 1 || !Request.Payload.GetPtr<FTerEventRefillPotionPayload>())
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("RefillPotion requires FTerEventRefillPotionPayload version 1.")));
		return;
	}

	const APawn* Player = Host->GetSessionPlayerPawn(Request.SessionId);
	const ATerPlayerState* State = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = IsValid(State) ? State->GetInventoryManagerComponent() : nullptr;
	if (!IsValid(Inventory) || !State->HasAuthority() || State->GetWorld() != GetWorld())
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("RefillPotion requires the event player's authoritative inventory.")));
		return;
	}

	// Charge notifications can synchronously change the inventory or end the event.
	const TArray<FTerInventoryEntry> Items = Inventory->GetInventoryEntries();
	for (const FTerInventoryEntry& Entry : Items)
	{
		if (!ActiveRequests.Contains(Request.RequestId))
		{
			return;
		}
		if (!IsValid(Inventory))
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(TEXT("RefillPotion lost the event player's inventory during refill.")));
			return;
		}

		UTerItemInstance* Item = Entry.GetItemInstance();
		if (!IsValid(Item) || !Inventory->ContainsItem(Item))
		{
			continue;
		}

		const UTerItemDefinition* Definition = Item->GetDefinition();
		const UTerItemFragment_Rechargeable* Rechargeable = Definition
			? Definition->FindFragment<UTerItemFragment_Rechargeable>()
			: nullptr;
		if (Rechargeable && !Rechargeable->RefillCharges(Inventory, Item))
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("RefillPotion could not refill '%s'."), *GetNameSafe(Definition))));
			return;
		}
	}

	FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
}

void UTerEventReceiverComponent::HandleRestoreHealth(FTerDialogueActionRequest Request)
{
	if (Request.PayloadVersion != 1 || !Request.Payload.GetPtr<FTerEventRestoreHealthPayload>())
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("RestoreHealth requires FTerEventRestoreHealthPayload version 1.")));
		return;
	}

	const APawn* Player = Host->GetSessionPlayerPawn(Request.SessionId);
	const ATerPlayerState* State = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	UAbilitySystemComponent* AbilitySystem = IsValid(State) ? State->GetAbilitySystemComponent() : nullptr;
	const FGameplayAttribute HealthAttribute = UTerPlayerAttributeSet::GetHealthAttribute();
	if (!IsValid(AbilitySystem) || !State->HasAuthority() || State->GetWorld() != GetWorld()
		|| AbilitySystem->GetAvatarActor() != Player || !AbilitySystem->HasAttributeSetForAttribute(HealthAttribute))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("RestoreHealth requires the event player's initialized authoritative ability system.")));
		return;
	}

	const float Health = AbilitySystem->GetNumericAttribute(HealthAttribute);
	if (Health <= 0.0f || AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("RestoreHealth requires a living event player.")));
		return;
	}

	const float MaxHealth = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxHealthAttribute());
	if (Health < MaxHealth)
	{
		AbilitySystem->SetNumericAttributeBase(HealthAttribute, MaxHealth);
	}

	// Health change listeners may synchronously end the event. FinishRequest checks whether it is still active.
	if (IsValid(this))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
	}
}

void UTerEventReceiverComponent::ClearEquipItemRequest(FGuid RequestId)
{
	TObjectPtr<UTerEventEquipItemOperation> Operation;
	if (EquipItemOperations.RemoveAndCopyValue(RequestId, Operation) && IsValid(Operation))
	{
		Operation->Cancel();
	}
}

void UTerEventReceiverComponent::HandleSpawnerAction(FTerDialogueActionRequest Request)
{
	const FTerEventSpawnerPayload* Payload = Request.Payload.GetPtr<FTerEventSpawnerPayload>();
	if (!Payload || Request.PayloadVersion != 1)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("Spawner Actions require FTerEventSpawnerPayload version 1.")));
		return;
	}

	if (Request.ActionTag == TerEventTags::Action_Spawn && Payload->bForceDetectPlayerAfterSpawn && !Request.bWaitForCompletion)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("Force Detect Player After Spawn requires WaitForCompletion.")));
		return;
	}

	TArray<AActor*> Actors;
	FText Error;
	if (!Host->ResolveRole(Payload->Role, Actors, Error))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed, Error);
		return;
	}
	TArray<ATerEnemySpawner*> Spawners;
	for (AActor* Actor : Actors)
	{
		ATerEnemySpawner* Spawner = Cast<ATerEnemySpawner>(Actor);
		if (!Spawner)
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("Role '%s': actor '%s' is not a TerEnemySpawner."),
					*Payload->Role.Key.ToString(), *Actor->GetPathName())));
			return;
		}
		Spawners.Add(Spawner);
	}
	if (Request.ActionTag == TerEventTags::Action_StartBossCombat)
	{
		HandleStartBossCombat(Request, Spawners);
		return;
	}

	// GetSpawnResult rejects targets that have not started BeginPlay before any spawn is requested.
	// A recorded defeat is already satisfied; a spawner currently executing BeginPlay remains eligible.
	for (ATerEnemySpawner* Spawner : Spawners)
	{
		if (Spawner->GetSpawnResult() == ETerEnemySpawnResult::Failed
			|| (Request.ActionTag == TerEventTags::Action_WaitDefeated
				&& Spawner->GetSpawnResult() != ETerEnemySpawnResult::AlreadyDefeated
				&& !IsValid(Spawner->GetSpawnedEnemy())))
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("Spawner '%s' is unavailable, or WaitDefeated was requested before spawning."),
					*Spawner->GetPathName())));
			return;
		}
	}

	FSpawnerWait& Wait = SpawnerWaits.Add(Request.RequestId);
	for (ATerEnemySpawner* Spawner : Spawners)
	{
		FSpawnerObservation Observation;
		Observation.Spawner = Spawner;
		Observation.StateHandle = Spawner->OnSpawnStateChanged.AddUObject(
			this, &ThisClass::HandleSpawnStateChanged, Request.RequestId);
		Wait.Observations.Add(Observation);
	}
	if (Request.ActionTag == TerEventTags::Action_Spawn)
	{
		for (ATerEnemySpawner* Spawner : Spawners)
		{
			// Spawn/BeginPlay callbacks may cancel this request or tear down another target.
			if (!ActiveRequests.Contains(Request.RequestId))
			{
				return;
			}
			if (!IsValid(Spawner) || Spawner->IsActorBeingDestroyed()
				|| Spawner->RequestSpawn() == ETerEnemySpawnResult::Failed)
			{
				FinishRequest(Request, ETerDialogueActionStatus::Failed,
					FText::FromString(TEXT("Spawn request was rejected or its target was destroyed.")));
				return;
			}
		}
	}
	if (FSpawnerWait* Pending = SpawnerWaits.Find(Request.RequestId))
	{
		Pending->bStarting = false;
		EvaluateSpawnerRequest(Request.RequestId);
	}
}

void UTerEventReceiverComponent::HandleStartBossCombat(
	FTerDialogueActionRequest Request, const TArray<ATerEnemySpawner*>& Spawners)
{
	APawn* PlayerPawn = Host->GetSessionPlayerPawn(Request.SessionId);
	if (!IsValid(PlayerPawn) || PlayerPawn->IsActorBeingDestroyed() || PlayerPawn->GetWorld() != GetWorld())
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("StartBossCombat requires the session Player's current Pawn.")));
		return;
	}
	TArray<TWeakObjectPtr<ABossAIController>> Controllers;
	for (ATerEnemySpawner* Spawner : Spawners)
	{
		APawn* Enemy = Spawner->GetSpawnedEnemy();
		ABossAIController* Controller = IsValid(Enemy) && !Enemy->IsActorBeingDestroyed()
			? Cast<ABossAIController>(Enemy->GetController()) : nullptr;
		if (!IsValid(Controller) || Controller->IsActorBeingDestroyed())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("Spawner '%s' has no spawned boss with BossAIController."), *Spawner->GetPathName())));
			return;
		}
		Controllers.Add(Controller);
	}
	for (const TWeakObjectPtr<ABossAIController>& WeakController : Controllers)
	{
		if (!ActiveRequests.Contains(Request.RequestId))
		{
			return;
		}
		ABossAIController* Controller = WeakController.Get();
		if (!IsValid(Controller) || Controller->IsActorBeingDestroyed()
			|| !IsValid(PlayerPawn) || PlayerPawn->IsActorBeingDestroyed())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(TEXT("StartBossCombat target became unavailable during execution.")));
			return;
		}
		Controller->StartCombat(PlayerPawn);
	}
	FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
}

void UTerEventReceiverComponent::HandleSpawnStateChanged(ATerEnemySpawner* Spawner, FGuid RequestId)
{
	EvaluateSpawnerRequest(RequestId);
}

void UTerEventReceiverComponent::EvaluateSpawnerRequest(FGuid RequestId)
{
	const FSpawnerWait* Wait = SpawnerWaits.Find(RequestId);
	const FTerDialogueActionRequest* Stored = ActiveRequests.Find(RequestId);
	if (!Wait || Wait->bStarting || !Stored)
	{
		return;
	}
	const FTerDialogueActionRequest Request = *Stored;
	bool bAllSatisfied = true;
	for (const FSpawnerObservation& Observation : Wait->Observations)
	{
		const ATerEnemySpawner* Spawner = Observation.Spawner.Get();
		const ETerEnemySpawnResult Result = IsValid(Spawner) ? Spawner->GetSpawnResult() : ETerEnemySpawnResult::Failed;
		if (Result == ETerEnemySpawnResult::Failed
			|| (Request.ActionTag == TerEventTags::Action_WaitDefeated
				&& Result != ETerEnemySpawnResult::AlreadyDefeated && !IsValid(Spawner->GetSpawnedEnemy())))
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(TEXT("Observed spawner failed, reset, ended play or lost its undefeated enemy.")));
			return;
		}
		const bool bSatisfied = Result == ETerEnemySpawnResult::AlreadyDefeated
			|| (Request.ActionTag == TerEventTags::Action_Spawn && Result == ETerEnemySpawnResult::CombatReady);
		bAllSatisfied &= bSatisfied;
	}
	if (!bAllSatisfied)
	{
		return;
	}

	const FTerEventSpawnerPayload* Payload = Request.Payload.GetPtr<FTerEventSpawnerPayload>();
	if (Request.ActionTag == TerEventTags::Action_Spawn && Payload && Payload->bForceDetectPlayerAfterSpawn)
	{
		TArray<TWeakObjectPtr<APawn>, TInlineAllocator<4>> Enemies;
		for (const FSpawnerObservation& Observation : Wait->Observations)
		{
			const ATerEnemySpawner* Spawner = Observation.Spawner.Get();
			if (Spawner->GetSpawnResult() == ETerEnemySpawnResult::AlreadyDefeated)
			{
				continue;
			}
			APawn* Enemy = Spawner->GetSpawnedEnemy();
			if (!IsValid(Enemy) || !Cast<ITerEventPlayerDetection>(Enemy))
			{
				FinishRequest(Request, ETerDialogueActionStatus::Failed,
					FText::FromString(FString::Printf(TEXT("Spawner '%s' has no enemy supporting forced player detection."), *Spawner->GetPathName())));
				return;
			}
			Enemies.AddUnique(Enemy);
		}

		// --- 인식 콜백 중 스폰 상태가 다시 바뀌어도 같은 요청을 재실행하지 않는다.
		ClearSpawnerRequest(RequestId);
		for (const TWeakObjectPtr<APawn>& Enemy : Enemies)
		{
			if (!ActiveRequests.Contains(RequestId))
			{
				return;
			}
			ATerCharacter* Player = Host ? Cast<ATerCharacter>(Host->GetSessionPlayerPawn(Request.SessionId)) : nullptr;
			ITerEventPlayerDetection* Detection = Cast<ITerEventPlayerDetection>(Enemy.Get());
			if (!IsValid(Player) || Player->IsActorBeingDestroyed() || Player->GetWorld() != GetWorld()
				|| !Detection || !Detection->ForceDetectPlayer(Player))
			{
				FinishRequest(Request, ETerDialogueActionStatus::Failed,
					FText::FromString(TEXT("Spawned enemy could not detect the session player.")));
				return;
			}
		}
	}
	FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
}

void UTerEventReceiverComponent::ClearSpawnerRequest(FGuid RequestId)
{
	FSpawnerWait Wait;
	if (!SpawnerWaits.RemoveAndCopyValue(RequestId, Wait))
	{
		return;
	}
	for (const FSpawnerObservation& Observation : Wait.Observations)
	{
		if (ATerEnemySpawner* Spawner = Observation.Spawner.Get())
		{
			Spawner->OnSpawnStateChanged.Remove(Observation.StateHandle);
		}
	}
}

void UTerEventReceiverComponent::HandleSetActive(FTerDialogueActionRequest Request)
{
	const FTerEventSetActivePayload* Payload = Request.Payload.GetPtr<FTerEventSetActivePayload>();
	if (!Payload || Request.PayloadVersion != 1)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("SetActive requires FTerEventSetActivePayload version 1.")));
		return;
	}

	TArray<AActor*> Actors;
	FText Error;
	if (!Host->ResolveRole(Payload->Role, Actors, Error))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed, Error);
		return;
	}
	for (const AActor* Actor : Actors)
	{
		if (!Actor->Implements<UTerEventActivatable>())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("Role '%s': actor '%s' does not implement TerEventActivatable."),
					*Payload->Role.Key.ToString(), *Actor->GetPathName())));
			return;
		}
	}

	for (AActor* Actor : Actors)
	{
		// Blueprint activation may reset the world, destroy the host or cancel this session.
		if (bShuttingDown || !IsValid(Host) || !ActiveRequests.Contains(Request.RequestId)
			|| !Host->OwnsRunningSession(Request.SessionId))
		{
			return;
		}
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(TEXT("SetActive target was destroyed during activation.")));
			return;
		}
		ITerEventActivatable::Execute_SetEventActive(Actor, Payload->bActive, Payload->bImmediate);
	}
	FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
}

void UTerEventReceiverComponent::HandleSendSignal(FTerDialogueActionRequest Request)
{
	const FTerEventSendSignalPayload* Payload = Request.Payload.GetPtr<FTerEventSendSignalPayload>();
	if (!Payload || Request.PayloadVersion != 1)
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(TEXT("SendSignal requires FTerEventSendSignalPayload version 1.")));
		return;
	}

	const FString SignalName = Payload->Signal.ToString();
	if (!Payload->Signal.IsValid())
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(FString::Printf(TEXT("SendSignal to role '%s' has no Signal tag."),
				*Payload->TargetRole.Key.ToString())));
		return;
	}

	TArray<AActor*> Actors;
	FText Error;
	if (!Host->ResolveRole(Payload->TargetRole, Actors, Error))
	{
		FinishRequest(Request, ETerDialogueActionStatus::Failed,
			FText::FromString(FString::Printf(TEXT("SendSignal '%s': %s"), *SignalName, *Error.ToString())));
		return;
	}

	// --- 하나라도 받을 수 없으면 어떤 액터도 호출하지 않는다.
	for (const AActor* Actor : Actors)
	{
		if (!Actor->Implements<UTerEventSignalReceiver>())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("SendSignal '%s': role '%s' actor '%s' does not implement TerEventSignalReceiver."),
					*SignalName, *Payload->TargetRole.Key.ToString(), *Actor->GetPathName())));
			return;
		}
	}

	FTerEventSignalContext Context;
	Context.PlayerPawn = Host->GetSessionPlayerPawn(Request.SessionId);
	Context.HostActor = Host->GetOwner();
	const FGameplayTag Signal = Payload->Signal;
	const FName RoleKey = Payload->TargetRole.Key;

	for (AActor* Actor : Actors)
	{
		// Blueprint handlers may reset the world, destroy the host or cancel this session.
		if (bShuttingDown || !IsValid(Host) || !ActiveRequests.Contains(Request.RequestId)
			|| !Host->OwnsRunningSession(Request.SessionId))
		{
			return;
		}
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			FinishRequest(Request, ETerDialogueActionStatus::Failed,
				FText::FromString(FString::Printf(TEXT("SendSignal '%s': a role '%s' actor was destroyed while signals were delivered."),
					*SignalName, *RoleKey.ToString())));
			return;
		}
		ITerEventSignalReceiver::Execute_ReceiveEventSignal(Actor, Signal, Context);
	}
	FinishRequest(Request, ETerDialogueActionStatus::Completed, FText());
}

void UTerEventReceiverComponent::FinishRequest(
	const FTerDialogueActionRequest& Request, ETerDialogueActionStatus Status, FText Error)
{
	const FTerDialogueActionRequest* Stored = ActiveRequests.Find(Request.RequestId);
	if (!Stored || Stored->SessionId != Request.SessionId)
	{
		return;
	}
	ClearSpawnerRequest(Request.RequestId);
	ClearEquipItemRequest(Request.RequestId);
	ActiveRequests.Remove(Request.RequestId);
	if (Status == ETerDialogueActionStatus::Failed)
	{
		UE_LOG(LogTer, Warning, TEXT("Event Receiver %s, session %s, action %s: %s"),
			*GetPathName(), *Request.SessionId.ToString(), *Request.ActionTag.ToString(), *Error.ToString());
	}

	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = Status;
	Completion.Error = Error;
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Event Receiver %s: completion rejected for inactive request %s."),
				*GetPathName(), *Request.RequestId.ToString());
		}
	}
}

void UTerEventReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	const FTerDialogueActionRequest* Stored = ActiveRequests.Find(Request.RequestId);
	if (Stored && Stored->SessionId == Request.SessionId)
	{
		ClearSpawnerRequest(Request.RequestId);
		ClearEquipItemRequest(Request.RequestId);
		ActiveRequests.Remove(Request.RequestId);
	}
}

void UTerEventReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (!bCancelled)
	{
		// Independent Forget waits survive normal Release and retain their own observations.
		return;
	}
	for (auto It = ActiveRequests.CreateIterator(); It; ++It)
	{
		if (It.Value().SessionId == SessionId)
		{
			ClearSpawnerRequest(It.Key());
			ClearEquipItemRequest(It.Key());
			It.RemoveCurrent();
		}
	}
}
