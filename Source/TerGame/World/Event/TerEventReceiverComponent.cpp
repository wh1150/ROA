#include "World/Event/TerEventReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventActivatable.h"
#include "World/Event/TerEventHost.h"
#include "World/Event/TerEventTags.h"

UTerEventReceiverComponent::UTerEventReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	Host = Cast<ATerEventHost>(GetOwner());
	UWorld* World = GetWorld();
	if (!IsValid(Host) || !Host->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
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
	FGameplayTagContainer Actions;
	Actions.AddTag(TerEventTags::Action_SetActive);
	bRegistered = Playback->RegisterReadyReceiver(this, Host, Actions);
	if (!bRegistered)
	{
		SetActiveListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Event Receiver %s: ready registration failed."), *GetPathName());
	}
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
				Playback->StopDialoguesForOwner(Host);
				Playback->UnregisterReceiver(this);
			}
		}
	}
	bRegistered = false;
	SetActiveListener.Unregister();
	ActiveRequests.Reset();
	Host = nullptr;
}

bool UTerEventReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

void UTerEventReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !IsValid(Host) || !Host->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != Host
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId)
		|| Channel != Request.ActionTag || ActiveRequests.Contains(Request.RequestId))
	{
		return;
	}

	ActiveRequests.Add(Request.RequestId, Request);
	if (Request.ActionTag == TerEventTags::Action_SetActive)
	{
		HandleSetActive(Request);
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

void UTerEventReceiverComponent::FinishRequest(
	const FTerDialogueActionRequest& Request, ETerDialogueActionStatus Status, FText Error)
{
	const FTerDialogueActionRequest* Stored = ActiveRequests.Find(Request.RequestId);
	if (!Stored || Stored->SessionId != Request.SessionId)
	{
		return;
	}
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
		ActiveRequests.Remove(Request.RequestId);
	}
}

void UTerEventReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (!bCancelled)
	{
		// SetActive is immediate; future independent Forget work must survive normal Release.
		return;
	}
	for (auto It = ActiveRequests.CreateIterator(); It; ++It)
	{
		if (It.Value().SessionId == SessionId)
		{
			It.RemoveCurrent();
		}
	}
}
