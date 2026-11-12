#include "World/Event/TerEventObjectiveReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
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
	ActionListener = Messages.RegisterListener(TerEventTags::Action_TrackObjective, this, &ThisClass::HandleAction);
	SnapshotListener = Messages.RegisterListener(TerPlayerTags::UI_Objective_Request, this, &ThisClass::HandleSnapshotRequest);
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_TrackObjective);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		ActionListener.Unregister();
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
	ActionListener.Unregister();
	SnapshotListener.Unregister();
	ResetListener.Unregister();
	ClearAll();
	Host = nullptr;
}

void UTerEventObjectiveReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !IsValid(Host) || !GetOwner()->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != GetOwner()
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId) || Channel != Request.ActionTag
		|| Operations.Contains(Request.RequestId))
	{
		return;
	}
	const FTerDialogueActionRequest Copy = Request;
	const FTerEventTrackObjectivePayload* Payload = Copy.Payload.GetPtr<FTerEventTrackObjectivePayload>();
	APlayerController* Player = Host->GetSessionPlayerController(Copy.SessionId);
	if (!Payload || Copy.PayloadVersion != 1 || !IsValid(Player)
		|| Payload->TargetCount < 1 || !Payload->Signal.IsValid())
	{
		Complete(Copy, false, FText::FromString(TEXT("TrackObjective requires version 1, a player, a valid signal and TargetCount >= 1.")));
		return;
	}

	// Completed panels remain available to late HUDs until the next objective for this player.
	TArray<FGuid> PreviousIds;
	Operations.GetKeys(PreviousIds);
	for (FGuid Id : PreviousIds)
	{
		const FTerEventObjectiveOperation* Previous = Operations.Find(Id);
		if (Previous && Previous->Snapshot.PlayerController == Player && Previous->Snapshot.bCompleted)
		{
			Cleanup(Id);
		}
	}
	if (!IsReceiverReady() || !IsValid(Host) || !Host->OwnsRunningSession(Copy.SessionId))
	{
		return;
	}
	FTerEventObjectiveOperation Operation;
	Operation.Request = Copy;
	Operation.Snapshot.PlayerController = Player;
	Operation.Snapshot.SessionId = Copy.SessionId;
	Operation.Snapshot.RequestId = Copy.RequestId;
	Operation.Snapshot.Title = FText::FromString(Payload->DisplayName);
	Operation.Snapshot.TargetCount = Payload->TargetCount;
	Operation.Snapshot.bVisible = true;
	Operation.Observer = NewObject<UTerObjectiveSignalObserver>(this);
	Operations.Add(Copy.RequestId, Operation);
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	if (!Operation.Observer->Start(Player, Payload->Signal,
		FSimpleDelegate::CreateUObject(this, &ThisClass::CountSignal, Copy.RequestId)))
	{
		Cleanup(Copy.RequestId);
		Complete(Copy, false, FText::FromString(TEXT("TrackObjective could not subscribe to this player's signal.")));
		return;
	}
	Publish(Operation.Snapshot);
}

void UTerEventObjectiveReceiverComponent::CountSignal(FGuid RequestId)
{
	FTerEventObjectiveOperation* Operation = Operations.Find(RequestId);
	if (!Operation || Operation->Snapshot.bCompleted || !IsReceiverReady())
	{
		return;
	}
	++Operation->Snapshot.CurrentCount;
	Operation->Snapshot.bCompleted = Operation->Snapshot.CurrentCount >= Operation->Snapshot.TargetCount;
	const FTerEventObjectiveOperation Copy = *Operation;
	if (Copy.Snapshot.bCompleted)
	{
		Copy.Observer->Stop();
	}
	Publish(Copy.Snapshot);
	// A HUD listener may synchronously cancel/reset the session.
	if (Copy.Snapshot.bCompleted && Operations.Contains(RequestId))
	{
		Complete(Copy.Request, true);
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
	// Copy identities, then re-check each operation after any synchronous listener side effects.
	const FTerObjectiveRequestMessage Request = Message;
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		const FTerEventObjectiveOperation* Operation = Operations.Find(Id);
		if (Operation && Operation->Snapshot.PlayerController == Request.PlayerController
			&& (!Request.RequestId.IsValid() || Request.RequestId == Id))
		{
			const FTerObjectiveChangedMessage Snapshot = Operation->Snapshot;
			Publish(Snapshot);
		}
	}
}

void UTerEventObjectiveReceiverComponent::Cleanup(FGuid RequestId)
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
	APlayerController* Player = Operation.Snapshot.PlayerController;
	bool bStillObserved = false;
	for (const auto& Pair : Operations)
	{
		bStillObserved |= Pair.Value.Snapshot.PlayerController == Player;
	}
	if (IsValid(Player) && !bStillObserved)
	{
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
	Operation.Snapshot.bVisible = false;
	Publish(Operation.Snapshot);
}

void UTerEventObjectiveReceiverComponent::Complete(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error)
{
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("TrackObjective request %s: %s"), *Request.RequestId.ToString(), *Error.ToString());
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
				UE_LOG(LogTer, Verbose, TEXT("TrackObjective completion rejected: %s"), *Request.RequestId.ToString());
			}
		}
	}
}

void UTerEventObjectiveReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	const FTerEventObjectiveOperation* Operation = Operations.Find(Request.RequestId);
	if (Operation && Operation->Request.SessionId == Request.SessionId)
	{
		Cleanup(Request.RequestId);
	}
}

void UTerEventObjectiveReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (bCancelled)
	{
		TArray<FGuid> Ids;
		Operations.GetKeys(Ids);
		for (FGuid Id : Ids)
		{
			const FTerEventObjectiveOperation* Operation = Operations.Find(Id);
			if (Operation && Operation->Request.SessionId == SessionId)
			{
				Cleanup(Id);
			}
		}
	}
}

void UTerEventObjectiveReceiverComponent::ClearAll()
{
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		Cleanup(Id);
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
