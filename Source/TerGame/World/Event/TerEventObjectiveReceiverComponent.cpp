#include "World/Event/TerEventObjectiveReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventUIPayload.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventObjectiveReceiverComponent::UTerEventObjectiveReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventObjectiveReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	if (!GetWorld() || !GetWorld()->IsGameWorld() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Host = UTerEventHostComponent::FindHostComponent(GetOwner());
	UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!Host || !Playback || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
	TrackListener = Messages.RegisterListener(TerEventTags::Action_TrackObjective, this, &ThisClass::HandleAction);
	ShowListener = Messages.RegisterListener(TerEventTags::Action_ShowObjective, this, &ThisClass::HandleAction);
	CompleteListener = Messages.RegisterListener(TerEventTags::Action_CompleteObjective, this, &ThisClass::HandleAction);
	SnapshotListener = Messages.RegisterListener(TerPlayerTags::UI_Objective_Request, this, &ThisClass::HandleSnapshotRequest);
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_TrackObjective);
	Tags.AddTag(TerEventTags::Action_ShowObjective);
	Tags.AddTag(TerEventTags::Action_CompleteObjective);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		TrackListener.Unregister();
		ShowListener.Unregister();
		CompleteListener.Unregister();
		SnapshotListener.Unregister();
		ResetListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Objective Receiver registration failed: %s"), *GetPathName());
		return;
	}
	Host->NotifyReceiverReady();
}

bool UTerEventObjectiveReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

float UTerEventObjectiveReceiverComponent::GetCompletionWaitSeconds() const
{
	return FMath::Max(0.f, CompletedHoldSeconds) + FMath::Max(0.f, FadeOutSeconds);
}

void UTerEventObjectiveReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventObjectiveReceiverComponent::ShutdownReceiver()
{
	if (bShuttingDown)
	{
		return;
	}
	bShuttingDown = true;
	if (bRegistered && GetWorld())
	{
		if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			Playback->StopDialoguesForOwner(Host);
			Playback->UnregisterReceiver(this);
		}
	}
	bRegistered = false;
	TrackListener.Unregister();
	ShowListener.Unregister();
	CompleteListener.Unregister();
	SnapshotListener.Unregister();
	ResetListener.Unregister();
	ClearAll();
	Host = nullptr;
}

bool UTerEventObjectiveReceiverComponent::AcceptRequest(FGameplayTag Channel, const FTerDialogueActionRequest& Request) const
{
	return IsReceiverReady() && IsValid(Host) && GetOwner()->HasAuthority()
		&& Request.CompletionOwner == this && Request.TargetActor == GetOwner()
		&& IsValid(Request.Runner) && Request.Runner->GetWorld() == GetWorld()
		&& Host->OwnsRunningSession(Request.SessionId) && Channel == Request.ActionTag
		&& !Operations.Contains(Request.RequestId) && !Finishing.Contains(Request.RequestId)
		&& !Entries.Contains(Request.RequestId);
}

void UTerEventObjectiveReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!AcceptRequest(Channel, Request))
	{
		return;
	}
	const FTerDialogueActionRequest Copy = Request;
	if (Channel == TerEventTags::Action_TrackObjective)
	{
		HandleTrack(Copy);
	}
	else if (Channel == TerEventTags::Action_ShowObjective)
	{
		HandleShow(Copy);
	}
	else if (Channel == TerEventTags::Action_CompleteObjective)
	{
		HandleCompleteObjective(Copy);
	}
}

void UTerEventObjectiveReceiverComponent::HandleTrack(const FTerDialogueActionRequest& Request)
{
	const FTerEventTrackObjectivePayload* Payload = Request.Payload.GetPtr<FTerEventTrackObjectivePayload>();
	APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	if (!Payload || Request.PayloadVersion != 1 || !IsValid(Player)
		|| Payload->TargetCount < 1 || !Payload->Signal.IsValid())
	{
		Complete(Request, false, FText::FromString(TEXT("TrackObjective requires version 1, a player, a valid signal and TargetCount >= 1.")));
		return;
	}

	FGuid EntryId = Payload->ObjectiveKey.IsNone() ? FGuid() : FindEntry(Request.SessionId, Payload->ObjectiveKey);
	if (EntryId.IsValid())
	{
		FTerEventObjectiveEntry& Entry = Entries[EntryId];
		if (Entry.TrackerRequestId.IsValid() && Operations.Contains(Entry.TrackerRequestId))
		{
			Complete(Request, false, FText::FromString(FString::Printf(
				TEXT("TrackObjective: objective '%s' is already being tracked."), *Payload->ObjectiveKey.ToString())));
			return;
		}
		ReopenEntry(EntryId);
		FTerEventObjectiveEntry& Reopened = Entries[EntryId];
		Reopened.Snapshot.CurrentCount = 0;
		Reopened.Snapshot.TargetCount = Payload->TargetCount;
		if (Reopened.Snapshot.Title.IsEmpty())
		{
			Reopened.Snapshot.Title = FText::FromString(Payload->DisplayName);
		}
	}
	else
	{
		// A missing key creates its objective so later CompleteObjective/TrackObjective can address it (D128 ⑦).
		EntryId = AddEntry(Request, Player, Payload->ObjectiveKey, Payload->DisplayName, Payload->TargetCount);
	}

	Entries[EntryId].TrackerRequestId = Request.RequestId;
	FTerEventObjectiveOperation Operation;
	Operation.Request = Request;
	Operation.EntryId = EntryId;
	Operation.Observer = NewObject<UTerObjectiveSignalObserver>(this);
	Operations.Add(Request.RequestId, Operation);
	if (!Operation.Observer->Start(Player, Payload->Signal,
		FSimpleDelegate::CreateUObject(this, &ThisClass::CountSignal, Request.RequestId)))
	{
		StopOperation(Request.RequestId);
		if (FTerEventObjectiveEntry* Entry = Entries.Find(EntryId); Entry && Entry->Key.IsNone())
		{
			RemoveEntry(EntryId);
		}
		else if (Entry)
		{
			Entry->Snapshot.CurrentCount = 0;
			Entry->Snapshot.TargetCount = 0;
			const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
			Publish(Snapshot);
		}
		Complete(Request, false, FText::FromString(TEXT("TrackObjective could not subscribe to this player's signal.")));
		return;
	}
	const FTerObjectiveChangedMessage Snapshot = Entries[EntryId].Snapshot;
	Publish(Snapshot);
}

void UTerEventObjectiveReceiverComponent::HandleShow(const FTerDialogueActionRequest& Request)
{
	const FTerEventShowObjectivePayload* Payload = Request.Payload.GetPtr<FTerEventShowObjectivePayload>();
	APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	if (!Payload || Request.PayloadVersion != 1 || !IsValid(Player) || Payload->ObjectiveKey.IsNone())
	{
		Complete(Request, false, FText::FromString(TEXT("ShowObjective requires version 1, a player and an ObjectiveKey.")));
		return;
	}

	FGuid EntryId = FindEntry(Request.SessionId, Payload->ObjectiveKey);
	if (EntryId.IsValid())
	{
		// Same key again: replace the text and reopen it (D128 ⑥). A running tracker keeps its count.
		ReopenEntry(EntryId);
		FTerEventObjectiveEntry& Entry = Entries[EntryId];
		Entry.Snapshot.Title = FText::FromString(Payload->DisplayName);
		if (!Entry.TrackerRequestId.IsValid())
		{
			Entry.Snapshot.CurrentCount = 0;
			Entry.Snapshot.TargetCount = 0;
		}
	}
	else
	{
		EntryId = AddEntry(Request, Player, Payload->ObjectiveKey, Payload->DisplayName, 0);
	}
	const FTerObjectiveChangedMessage Snapshot = Entries[EntryId].Snapshot;
	Publish(Snapshot);
	// The objective outlives this Action; it ends with CompleteObjective or the session (Release).
	Complete(Request, true);
}

void UTerEventObjectiveReceiverComponent::HandleCompleteObjective(const FTerDialogueActionRequest& Request)
{
	const FTerEventCompleteObjectivePayload* Payload = Request.Payload.GetPtr<FTerEventCompleteObjectivePayload>();
	if (!Payload || Request.PayloadVersion != 1 || Payload->ObjectiveKey.IsNone())
	{
		Complete(Request, false, FText::FromString(TEXT("CompleteObjective requires version 1 and an ObjectiveKey.")));
		return;
	}
	const FGuid EntryId = FindEntry(Request.SessionId, Payload->ObjectiveKey);
	if (!EntryId.IsValid())
	{
		Complete(Request, false, FText::FromString(FString::Printf(
			TEXT("CompleteObjective: objective '%s' is not shown in this session."), *Payload->ObjectiveKey.ToString())));
		return;
	}

	// A tracker counting into this objective is satisfied by the explicit completion.
	const FGuid TrackerId = Entries[EntryId].TrackerRequestId;
	if (const FTerEventObjectiveOperation* Tracker = TrackerId.IsValid() ? Operations.Find(TrackerId) : nullptr)
	{
		const FTerDialogueActionRequest TrackerRequest = Tracker->Request;
		StopOperation(TrackerId);
		Complete(TrackerRequest, true);
		if (!IsReceiverReady() || !IsValid(Host) || !Host->OwnsRunningSession(Request.SessionId))
		{
			return;
		}
	}
	FTerEventObjectiveEntry* Entry = Entries.Find(EntryId);
	if (!Entry)
	{
		Complete(Request, true);
		return;
	}
	if (!Entry->Snapshot.bCompleted)
	{
		Entry->Snapshot.bCompleted = true;
		const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
		Publish(Snapshot);
	}
	FinishAfterEntryCompleted(Request);
}

void UTerEventObjectiveReceiverComponent::CountSignal(FGuid RequestId)
{
	const FTerEventObjectiveOperation* Operation = Operations.Find(RequestId);
	FTerEventObjectiveEntry* Entry = Operation ? Entries.Find(Operation->EntryId) : nullptr;
	if (!Entry || Entry->Snapshot.bCompleted || !IsReceiverReady())
	{
		return;
	}
	++Entry->Snapshot.CurrentCount;
	Entry->Snapshot.bCompleted = Entry->Snapshot.CurrentCount >= Entry->Snapshot.TargetCount;
	const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
	const FTerDialogueActionRequest Request = Operation->Request;
	if (Snapshot.bCompleted)
	{
		StopOperation(RequestId);
	}
	Publish(Snapshot);
	// A HUD listener may synchronously cancel/reset the session; FinishAfterEntryCompleted re-checks ownership.
	if (Snapshot.bCompleted)
	{
		FinishAfterEntryCompleted(Request);
	}
}

FGuid UTerEventObjectiveReceiverComponent::FindEntry(FGuid SessionId, FName Key) const
{
	for (const auto& Pair : Entries)
	{
		if (!Key.IsNone() && Pair.Value.Key == Key && Pair.Value.Snapshot.SessionId == SessionId)
		{
			return Pair.Key;
		}
	}
	return FGuid();
}

FGuid UTerEventObjectiveReceiverComponent::AddEntry(const FTerDialogueActionRequest& Request, APlayerController* Player,
	FName Key, const FString& Title, int32 TargetCount)
{
	FTerEventObjectiveEntry Entry;
	Entry.Key = Key;
	Entry.Snapshot.PlayerController = Player;
	Entry.Snapshot.SessionId = Request.SessionId;
	Entry.Snapshot.RequestId = Request.RequestId;
	Entry.Snapshot.Title = FText::FromString(Title);
	Entry.Snapshot.TargetCount = TargetCount;
	Entry.Snapshot.bVisible = true;
	Entries.Add(Request.RequestId, Entry);
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	return Request.RequestId;
}

void UTerEventObjectiveReceiverComponent::ReopenEntry(FGuid EntryId)
{
	FTerEventObjectiveEntry* Entry = Entries.Find(EntryId);
	if (!Entry)
	{
		return;
	}
	Entry->Snapshot.bCompleted = false;
	Entry->Snapshot.bFadingOut = false;
	Entry->Snapshot.CompletedHoldSeconds = 0.f;
	Entry->Snapshot.FadeOutSeconds = 0.f;
	// A reopened objective must not be hidden by a fade that started before it reopened.
	for (auto& Pair : Finishing)
	{
		Pair.Value.EntryIds.Remove(EntryId);
	}
}

void UTerEventObjectiveReceiverComponent::FinishAfterEntryCompleted(const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !IsValid(Host) || !Host->OwnsRunningSession(Request.SessionId))
	{
		return;
	}
	TArray<FGuid> Ids;
	bool bAllCompleted = true;
	for (const auto& Pair : Entries)
	{
		const FTerObjectiveChangedMessage& Snapshot = Pair.Value.Snapshot;
		if (Snapshot.SessionId != Request.SessionId || !Snapshot.bVisible)
		{
			continue;
		}
		bAllCompleted &= Snapshot.bCompleted;
		// Entries already fading belong to an earlier finish that hides them.
		if (!Snapshot.bFadingOut)
		{
			Ids.Add(Pair.Key);
		}
	}
	const float Wait = GetCompletionWaitSeconds();
	if (!bAllCompleted || Ids.IsEmpty())
	{
		Complete(Request, true);
		return;
	}
	UWorld* World = GetWorld();
	if (Wait <= 0.f || !World)
	{
		for (const FGuid& Id : Ids)
		{
			RemoveEntry(Id);
		}
		if (IsReceiverReady() && IsValid(Host) && Host->OwnsRunningSession(Request.SessionId))
		{
			Complete(Request, true);
		}
		return;
	}

	TArray<FTerObjectiveChangedMessage> Snapshots;
	for (const FGuid& Id : Ids)
	{
		FTerObjectiveChangedMessage& Snapshot = Entries[Id].Snapshot;
		Snapshot.bFadingOut = true;
		Snapshot.CompletedHoldSeconds = FMath::Max(0.f, CompletedHoldSeconds);
		Snapshot.FadeOutSeconds = FMath::Max(0.f, FadeOutSeconds);
		Snapshots.Add(Snapshot);
	}
	FTerEventObjectiveFinish& Finish = Finishing.Add(Request.RequestId);
	Finish.Request = Request;
	Finish.EntryIds = Ids;
	World->GetTimerManager().SetTimer(Finish.Timer,
		FTimerDelegate::CreateUObject(this, &ThisClass::HandleFinishTimer, Request.RequestId), Wait, false);
	// Registered before publishing so a synchronous cancel from a HUD listener clears this wait.
	for (const FTerObjectiveChangedMessage& Snapshot : Snapshots)
	{
		if (!Finishing.Contains(Request.RequestId))
		{
			return;
		}
		Publish(Snapshot);
	}
}

void UTerEventObjectiveReceiverComponent::HandleFinishTimer(FGuid RequestId)
{
	FTerEventObjectiveFinish Finish;
	if (!Finishing.RemoveAndCopyValue(RequestId, Finish))
	{
		return;
	}
	for (const FGuid& Id : Finish.EntryIds)
	{
		RemoveEntry(Id);
	}
	if (IsReceiverReady() && IsValid(Host) && Host->OwnsRunningSession(Finish.Request.SessionId))
	{
		Complete(Finish.Request, true);
	}
}

void UTerEventObjectiveReceiverComponent::Publish(const FTerObjectiveChangedMessage& Snapshot)
{
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Objective_Changed, Snapshot);
	}
}

void UTerEventObjectiveReceiverComponent::HandleSnapshotRequest(FGameplayTag Channel, const FTerObjectiveRequestMessage& Message)
{
	if (!IsValid(Message.PlayerController) || Message.PlayerController->GetWorld() != GetWorld())
	{
		return;
	}
	// Copy identities, then re-check each entry after any synchronous listener side effects.
	const FTerObjectiveRequestMessage Request = Message;
	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		const FTerEventObjectiveEntry* Entry = Entries.Find(Id);
		if (Entry && Entry->Snapshot.PlayerController == Request.PlayerController
			&& (!Request.RequestId.IsValid() || Request.RequestId == Id))
		{
			const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
			Publish(Snapshot);
		}
	}
}

void UTerEventObjectiveReceiverComponent::StopOperation(FGuid RequestId)
{
	FTerEventObjectiveOperation Operation;
	if (!Operations.RemoveAndCopyValue(RequestId, Operation))
	{
		return;
	}
	if (Operation.Observer)
	{
		Operation.Observer->Stop();
	}
	if (FTerEventObjectiveEntry* Entry = Entries.Find(Operation.EntryId); Entry && Entry->TrackerRequestId == RequestId)
	{
		Entry->TrackerRequestId.Invalidate();
	}
}

void UTerEventObjectiveReceiverComponent::ClearFinish(FGuid RequestId)
{
	FTerEventObjectiveFinish Finish;
	if (!Finishing.RemoveAndCopyValue(RequestId, Finish))
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Finish.Timer);
	}
	for (const FGuid& Id : Finish.EntryIds)
	{
		RemoveEntry(Id);
	}
}

void UTerEventObjectiveReceiverComponent::RemoveEntry(FGuid EntryId)
{
	FTerEventObjectiveEntry Entry;
	if (!Entries.RemoveAndCopyValue(EntryId, Entry))
	{
		return;
	}
	if (Entry.TrackerRequestId.IsValid())
	{
		StopOperation(Entry.TrackerRequestId);
	}
	APlayerController* Player = Entry.Snapshot.PlayerController;
	bool bStillShown = false;
	for (const auto& Pair : Entries)
	{
		bStillShown |= Pair.Value.Snapshot.PlayerController == Player;
	}
	if (IsValid(Player) && !bStillShown)
	{
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
	Entry.Snapshot.bVisible = false;
	Publish(Entry.Snapshot);
}

void UTerEventObjectiveReceiverComponent::Complete(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error)
{
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Objective request %s (%s): %s"), *Request.RequestId.ToString(),
			*Request.ActionTag.ToString(), *Error.ToString());
	}
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = Error;
	if (GetWorld())
	{
		if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			if (!Playback->CompleteReceiverActionWithResult(this, Completion))
			{
				UE_LOG(LogTer, Verbose, TEXT("Objective completion rejected: %s"), *Request.RequestId.ToString());
			}
		}
	}
}

void UTerEventObjectiveReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (const FTerEventObjectiveOperation* Operation = Operations.Find(Request.RequestId);
		Operation && Operation->Request.SessionId == Request.SessionId)
	{
		const FGuid EntryId = Operation->EntryId;
		StopOperation(Request.RequestId);
		if (FTerEventObjectiveEntry* Entry = Entries.Find(EntryId))
		{
			if (Entry->Key.IsNone())
			{
				RemoveEntry(EntryId);
			}
			else if (!Entry->Snapshot.bCompleted)
			{
				// The keyed objective stays shown for its session; only the abandoned count disappears.
				Entry->Snapshot.CurrentCount = 0;
				Entry->Snapshot.TargetCount = 0;
				const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
				Publish(Snapshot);
			}
		}
	}
	if (const FTerEventObjectiveFinish* Finish = Finishing.Find(Request.RequestId);
		Finish && Finish->Request.SessionId == Request.SessionId)
	{
		ClearFinish(Request.RequestId);
	}
}

void UTerEventObjectiveReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	// Called once when the session finishes (normally or not): its objectives end with it (D126).
	ClearSession(SessionId);
}

void UTerEventObjectiveReceiverComponent::ClearSession(FGuid SessionId)
{
	TArray<FGuid> FinishIds;
	Finishing.GetKeys(FinishIds);
	for (FGuid Id : FinishIds)
	{
		if (const FTerEventObjectiveFinish* Finish = Finishing.Find(Id); Finish && Finish->Request.SessionId == SessionId)
		{
			ClearFinish(Id);
		}
	}
	TArray<FGuid> OperationIds;
	Operations.GetKeys(OperationIds);
	for (FGuid Id : OperationIds)
	{
		if (const FTerEventObjectiveOperation* Operation = Operations.Find(Id); Operation && Operation->Request.SessionId == SessionId)
		{
			StopOperation(Id);
		}
	}
	TArray<FGuid> EntryIds;
	Entries.GetKeys(EntryIds);
	for (FGuid Id : EntryIds)
	{
		if (const FTerEventObjectiveEntry* Entry = Entries.Find(Id); Entry && Entry->Snapshot.SessionId == SessionId)
		{
			RemoveEntry(Id);
		}
	}
}

void UTerEventObjectiveReceiverComponent::ClearAll()
{
	TArray<FGuid> FinishIds;
	Finishing.GetKeys(FinishIds);
	for (FGuid Id : FinishIds)
	{
		ClearFinish(Id);
	}
	TArray<FGuid> OperationIds;
	Operations.GetKeys(OperationIds);
	for (FGuid Id : OperationIds)
	{
		StopOperation(Id);
	}
	TArray<FGuid> EntryIds;
	Entries.GetKeys(EntryIds);
	for (FGuid Id : EntryIds)
	{
		RemoveEntry(Id);
	}
}

void UTerEventObjectiveReceiverComponent::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld())
	{
		ClearAll();
	}
}

void UTerEventObjectiveReceiverComponent::HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason)
{
	if (GetWorld())
	{
		if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			Playback->StopDialoguesForOwner(Host);
		}
	}
	ClearAll();
}
