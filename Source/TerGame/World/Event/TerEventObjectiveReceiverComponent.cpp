#include "World/Event/TerEventObjectiveReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventUIPayload.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventObjectiveReceiverComponent::UTerEventObjectiveReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventObjectiveReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetWorld()->IsGameWorld() || !GetOwner()->HasAuthority())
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
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_IssueObjective);
	Tags.AddTag(TerEventTags::Action_WaitObjectiveSatisfied);
	Tags.AddTag(TerEventTags::Action_SatisfySubObjective);
	Tags.AddTag(TerEventTags::Action_FinishObjective);
	for (FGameplayTag Tag : Tags)
	{
		ActionListeners.Add(Messages.RegisterListener(Tag, this, &ThisClass::HandleAction));
	}
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		for (FGameplayMessageListenerHandle& Listener : ActionListeners)
		{
			Listener.Unregister();
		}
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
	for (FGameplayMessageListenerHandle& Listener : ActionListeners)
	{
		Listener.Unregister();
	}
	ResetListener.Unregister();
	for (const TWeakObjectPtr<UTerObjectiveTrackerComponent>& WeakTracker : BoundTrackers)
	{
		if (UTerObjectiveTrackerComponent* Tracker = WeakTracker.Get())
		{
			Tracker->OnChanged.RemoveAll(this);
		}
	}
	BoundTrackers.Reset();
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		StopOperation(Id);
	}
	const TMap<FGuid, TObjectPtr<UTerObjectiveTrackerComponent>> Sessions = MoveTemp(SessionTrackers);
	for (const auto& Pair : Sessions)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->ClearEventSession(Pair.Key);
		}
	}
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
	UTerObjectiveTrackerComponent* Tracker = UTerObjectiveTrackerComponent::Find(Host->GetSessionPlayerController(Copy.SessionId));
	if (!Tracker)
	{
		Complete(Copy, false, TEXT("PlayerState has no Objective tracker."));
		return;
	}
	if (!BoundTrackers.Contains(Tracker))
	{
		BoundTrackers.Add(Tracker);
		Tracker->OnChanged.AddUObject(this, &ThisClass::PumpOperations);
	}
	SessionTrackers.Add(Copy.SessionId, Tracker);
	FTerEventObjectiveOperation& Operation = Operations.Add(Copy.RequestId);
	Operation.Request = Copy;
	Operation.Tracker = Tracker;
	PumpOperations();
}

void UTerEventObjectiveReceiverComponent::PumpOperations()
{
	if (!IsReceiverReady())
	{
		return;
	}
	if (bPumping)
	{
		bPumpAgain = true;
		return;
	}
	TGuardValue<bool> Guard(bPumping, true);
	do
	{
		bPumpAgain = false;
		TArray<FGuid> Ids;
		Operations.GetKeys(Ids);
		for (FGuid Id : Ids)
		{
			if (!IsReceiverReady())
			{
				return;
			}
			ProcessOperation(Id);
		}
	}
	while (bPumpAgain);
}

void UTerEventObjectiveReceiverComponent::ProcessOperation(FGuid RequestId)
{
	const FTerEventObjectiveOperation* Operation = Operations.Find(RequestId);
	if (!Operation || Operation->bFinishing)
	{
		return;
	}
	const FTerDialogueActionRequest Request = Operation->Request;
	UTerObjectiveTrackerComponent* Tracker = Operation->Tracker;
	if (!IsValid(Tracker) || !Host->OwnsRunningSession(Request.SessionId))
	{
		StopOperation(RequestId);
		return;
	}
	if (Tracker->IsTableLoading())
	{
		return;
	}

	const bool bSubPayload = Request.ActionTag == TerEventTags::Action_WaitObjectiveSatisfied
		|| Request.ActionTag == TerEventTags::Action_SatisfySubObjective;
	const FTerEventObjectiveSubPayload* Sub = Request.Payload.GetPtr<FTerEventObjectiveSubPayload>();
	const FTerEventObjectivePayload* Payload = bSubPayload ? static_cast<const FTerEventObjectivePayload*>(Sub)
		: Request.Payload.GetPtr<FTerEventObjectivePayload>();
	FString Error;
	bool bSuccess = false;
	FGuid CompletedId;
	if (!Payload || Request.PayloadVersion != 1)
	{
		Error = TEXT("Objective Action requires its registered version 1 payload.");
	}
	else if (Request.ActionTag == TerEventTags::Action_IssueObjective)
	{
		bSuccess = Tracker->Issue(Payload->ObjectiveId, Payload->Layer, Request.SessionId, Error);
	}
	else if (Request.ActionTag == TerEventTags::Action_SatisfySubObjective)
	{
		bSuccess = Tracker->SatisfySubObjective(Payload->ObjectiveId, Payload->Layer, Request.SessionId, Sub->SubObjectiveKey, Error);
	}
	else if (Request.ActionTag == TerEventTags::Action_WaitObjectiveSatisfied)
	{
		bool bSatisfied = false;
		bSuccess = Tracker->QuerySatisfied(Payload->ObjectiveId, Payload->Layer, Request.SessionId, Sub->SubObjectiveKey, bSatisfied, Error);
		if (bSuccess && !bSatisfied)
		{
			return;
		}
	}
	else if (Request.ActionTag == TerEventTags::Action_FinishObjective)
	{
		bSuccess = Tracker->CompleteObjective(Payload->ObjectiveId, Payload->Layer, Request.SessionId, CompletedId, Error);
	}
	if (!Operations.Contains(RequestId))
	{
		if (CompletedId.IsValid())
		{
			Tracker->EndCompletionPresentation({CompletedId});
		}
		return;
	}
	if (bSuccess && CompletedId.IsValid())
	{
		const TArray<FGuid> PresentationIds = Tracker->BeginCompletionPresentation(CompletedId, CompletedHoldSeconds, FadeOutSeconds);
		if (!PresentationIds.IsEmpty())
		{
			FTerEventObjectiveOperation& Finishing = Operations.FindChecked(RequestId);
			Finishing.bFinishing = true;
			Finishing.PresentationIds = PresentationIds;
			const float Wait = GetCompletionWaitSeconds();
			if (Wait > 0.f)
			{
				GetWorld()->GetTimerManager().SetTimer(Finishing.Timer,
					FTimerDelegate::CreateUObject(this, &ThisClass::HandleFinishTimer, RequestId), Wait, false);
				Tracker->PublishCompletionPresentation(PresentationIds);
			}
			else
			{
				HandleFinishTimer(RequestId);
			}
			return;
		}
	}
	Operations.Remove(RequestId);
	Complete(Request, bSuccess, Error);
}

void UTerEventObjectiveReceiverComponent::HandleFinishTimer(FGuid RequestId)
{
	FTerEventObjectiveOperation Operation;
	if (!Operations.RemoveAndCopyValue(RequestId, Operation))
	{
		return;
	}
	if (IsValid(Operation.Tracker))
	{
		Operation.Tracker->EndCompletionPresentation(Operation.PresentationIds);
	}
	if (IsReceiverReady() && IsValid(Host) && Host->OwnsRunningSession(Operation.Request.SessionId))
	{
		Complete(Operation.Request, true);
	}
}

void UTerEventObjectiveReceiverComponent::StopOperation(FGuid RequestId)
{
	FTerEventObjectiveOperation Operation;
	if (!Operations.RemoveAndCopyValue(RequestId, Operation))
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(Operation.Timer);
	if (IsValid(Operation.Tracker) && !Operation.PresentationIds.IsEmpty())
	{
		Operation.Tracker->EndCompletionPresentation(Operation.PresentationIds);
	}
}

void UTerEventObjectiveReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (const FTerEventObjectiveOperation* Operation = Operations.Find(Request.RequestId);
		Operation && Operation->Request.SessionId == Request.SessionId)
	{
		StopOperation(Request.RequestId);
	}
}

void UTerEventObjectiveReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (const FTerEventObjectiveOperation* Operation = Operations.Find(Id);
			Operation && Operation->Request.SessionId == SessionId)
		{
			StopOperation(Id);
		}
	}
	TObjectPtr<UTerObjectiveTrackerComponent> Tracker;
	if (SessionTrackers.RemoveAndCopyValue(SessionId, Tracker) && IsValid(Tracker))
	{
		Tracker->ClearEventSession(SessionId);
	}
}

void UTerEventObjectiveReceiverComponent::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld())
	{
		return;
	}
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		StopOperation(Id);
	}
}

void UTerEventObjectiveReceiverComponent::Complete(FTerDialogueActionRequest Request, bool bSuccess, const FString& Error)
{
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Objective request %s (%s): %s"), *Request.RequestId.ToString(), *Request.ActionTag.ToString(), *Error);
	}
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = FText::FromString(Error);
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->CompleteReceiverActionWithResult(this, Completion);
	}
}
