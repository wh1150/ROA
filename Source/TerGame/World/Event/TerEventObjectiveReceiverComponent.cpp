#include "World/Event/TerEventObjectiveReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventObjectivePayload.h"
#include "World/Event/TerEventTags.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"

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
	IssueListener = Messages.RegisterListener(TerEventTags::Action_IssueObjective, this, &ThisClass::HandleAction);
	CheckListener = Messages.RegisterListener(TerEventTags::Action_CheckObjective, this, &ThisClass::HandleAction);
	CompleteListener = Messages.RegisterListener(TerEventTags::Action_CompleteObjective, this, &ThisClass::HandleAction);
	ResetListener = Messages.RegisterListener(TerEventTags::Action_ResetObjective, this, &ThisClass::HandleAction);
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_IssueObjective);
	Tags.AddTag(TerEventTags::Action_CheckObjective);
	Tags.AddTag(TerEventTags::Action_CompleteObjective);
	Tags.AddTag(TerEventTags::Action_ResetObjective);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		IssueListener.Unregister();
		CheckListener.Unregister();
		CompleteListener.Unregister();
		ResetListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Objective Receiver registration failed: %s"), *GetPathName());
		return;
	}
	Host->NotifyReceiverReady();
}

void UTerEventObjectiveReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

bool UTerEventObjectiveReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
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
	IssueListener.Unregister();
	CheckListener.Unregister();
	CompleteListener.Unregister();
	ResetListener.Unregister();
	PendingChecks.Reset();
	StopObserving();
	Host = nullptr;
}

void UTerEventObjectiveReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !IsValid(Host) || !GetOwner()->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != GetOwner()
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId) || Channel != Request.ActionTag
		|| PendingChecks.Contains(Request.RequestId))
	{
		return;
	}
	const FTerDialogueActionRequest Copy = Request;
	APlayerController* Controller = Host->GetSessionPlayerController(Copy.SessionId);
	ATerPlayerState* Player = Controller ? Controller->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerObjectiveTrackerComponent* Tracker = Player ? Player->FindComponentByClass<UTerObjectiveTrackerComponent>() : nullptr;
	if (Copy.PayloadVersion != 1 || !Tracker)
	{
		Finish(Copy, false, FGameplayTag(), FText::FromString(TEXT("Objective Action requires version 1 and a player tracker.")));
		return;
	}

	if (Channel == TerEventTags::Action_IssueObjective)
	{
		const FTerEventIssueObjectivePayload* Payload = Copy.Payload.GetPtr<FTerEventIssueObjectivePayload>();
		const bool bSuccess = Payload && !Payload->ObjectiveId.IsNone()
			&& Tracker->Issue(Payload->ObjectiveId, Payload->bResetProgress);
		Finish(Copy, bSuccess, FGameplayTag(), bSuccess ? FText() : FText::FromString(TEXT("IssueObjective failed: invalid ObjectiveId.")));
		return;
	}
	if (Channel == TerEventTags::Action_CompleteObjective)
	{
		const FTerEventCompleteObjectivePayload* Payload = Copy.Payload.GetPtr<FTerEventCompleteObjectivePayload>();
		const bool bSuccess = Payload && !Payload->ObjectiveId.IsNone() && Tracker->Complete(Payload->ObjectiveId);
		Finish(Copy, bSuccess, FGameplayTag(), bSuccess ? FText() : FText::FromString(TEXT("CompleteObjective failed: invalid ObjectiveId.")));
		return;
	}
	if (Channel == TerEventTags::Action_ResetObjective)
	{
		const FTerEventResetObjectivePayload* Payload = Copy.Payload.GetPtr<FTerEventResetObjectivePayload>();
		const bool bSuccess = Payload && !Payload->ObjectiveId.IsNone()
			&& Tracker->Reset(Payload->ObjectiveId);

		Finish(Copy, bSuccess, FGameplayTag(),
			bSuccess ? FText() : FText::FromString(TEXT("ResetObjective failed: invalid ObjectiveId.")));
		return;
	}

	const FTerEventCheckObjectivePayload* Payload = Copy.Payload.GetPtr<FTerEventCheckObjectivePayload>();
	if (!Payload || Payload->ObjectiveId.IsNone() || (Payload->bWait && !Copy.bWaitForCompletion))
	{
		Finish(Copy, false, FGameplayTag(), FText::FromString(TEXT("CheckObjective requires an ObjectiveId; bWait requires WaitForCompletion.")));
		return;
	}
	if (Tracker->IsCompleted(Payload->ObjectiveId))
	{
		Finish(Copy, true, TerEventTags::Outcome_Objective_Completed);
		return;
	}
	if (!Payload->bWait)
	{
		Finish(Copy, true, TerEventTags::Outcome_Objective_Incomplete);
		return;
	}
	// A host has one running player session. Cancel/Release removes its wait before reuse.
	if (ObservedTracker.Get() != Tracker)
	{
		StopObserving();
		ObservedTracker = Tracker;
		CompletedHandle = Tracker->OnObjectiveCompleted.AddUObject(this, &ThisClass::HandleObjectiveCompleted);
	}
	PendingChecks.Add(Copy.RequestId, Copy);
}

void UTerEventObjectiveReceiverComponent::HandleObjectiveCompleted(FName ObjectiveId)
{
	TArray<FGuid> RequestIds;
	PendingChecks.GetKeys(RequestIds);
	for (FGuid RequestId : RequestIds)
	{
		const FTerDialogueActionRequest* Request = PendingChecks.Find(RequestId);
		if (!Request)
		{
			continue;
		}
		const FTerEventCheckObjectivePayload* Payload = Request->Payload.GetPtr<FTerEventCheckObjectivePayload>();
		if (Payload && Payload->ObjectiveId == ObjectiveId)
		{
			Finish(*Request, true, TerEventTags::Outcome_Objective_Completed);
		}
	}
}

void UTerEventObjectiveReceiverComponent::Finish(FTerDialogueActionRequest Request, bool bSuccess,
	FGameplayTag Outcome, const FText& Error)
{
	PendingChecks.Remove(Request.RequestId);
	if (PendingChecks.IsEmpty())
	{
		StopObserving();
	}
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Objective Action %s: %s"), *Request.RequestId.ToString(), *Error.ToString());
	}
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.OutcomeTag = Outcome;
	Completion.Error = Error;
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld() ? GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>() : nullptr)
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Objective completion rejected: %s"), *Request.RequestId.ToString());
		}
	}
}

void UTerEventObjectiveReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	const FTerDialogueActionRequest* Stored = PendingChecks.Find(Request.RequestId);
	if (Stored && Stored->SessionId == Request.SessionId)
	{
		PendingChecks.Remove(Request.RequestId);
		if (PendingChecks.IsEmpty())
		{
			StopObserving();
		}
	}
}

void UTerEventObjectiveReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	for (auto It = PendingChecks.CreateIterator(); It; ++It)
	{
		if (It.Value().SessionId == SessionId && It.Value().Runner == Runner)
		{
			It.RemoveCurrent();
		}
	}
	if (PendingChecks.IsEmpty())
	{
		StopObserving();
	}
}

void UTerEventObjectiveReceiverComponent::StopObserving()
{
	if (UTerObjectiveTrackerComponent* Tracker = ObservedTracker.Get())
	{
		Tracker->OnObjectiveCompleted.Remove(CompletedHandle);
	}
	ObservedTracker.Reset();
	CompletedHandle.Reset();
}
