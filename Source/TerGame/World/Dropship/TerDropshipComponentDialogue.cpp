#include "World/Dropship/TerDropshipComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerEventDropshipPayload.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"

// ---- Dialogue route ----------------------------------------------------------
// The host's event receiver stays receive-only. This dropship subscribes to the DropshipDelivery channel
// on the message router and is the registered completion owner for that Action on its host.

void UTerDropshipComponent::RegisterDialogueRoute()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (bDialogueRegistered || !IsValid(Owner) || !Owner->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
		return;
	}
	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!IsValid(Messages) || !IsValid(Playback))
	{
		return;
	}

	UTerEventHostComponent* Host = nullptr;
	for (const TSoftObjectPtr<AActor>& HostActor : EventHosts)
	{
		const AActor* HostOwner = HostActor.Get();
		Host = IsValid(HostOwner) ? UTerEventHostComponent::FindHostComponent(HostOwner) : nullptr;
		if (IsValid(Host))
		{
			break;
		}
	}
	if (!IsValid(Host) && EventHosts.IsEmpty())
	{
		// One-time scan for a host that binds this dropship in any role.
		for (TActorIterator<AActor> It(World); It && !IsValid(Host); ++It)
		{
			UTerEventHostComponent* Candidate = UTerEventHostComponent::FindHostComponent(*It);
			if (!IsValid(Candidate))
			{
				continue;
			}
			for (const TPair<FName, FTerEventRoleBinding>& Pair : Candidate->GetRoleBindings())
			{
				if (Pair.Value.Actors.Contains(Owner))
				{
					Host = Candidate;
					break;
				}
			}
		}
	}
	if (!IsValid(Host))
	{
		// The host may stream in later; retry for a while before giving up.
		if (++DialogueRouteAttempts <= 30)
		{
			World->GetTimerManager().SetTimer(DialogueRouteRetry, this, &ThisClass::RegisterDialogueRoute, 1.0f, false);
		}
		return;
	}

	FGameplayTagContainer Actions;
	Actions.AddTag(TerEventTags::Action_DropshipDelivery);
	if (!Playback->RegisterReadyReceiver(this, Host->GetOwner(), Actions))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: could not register on host %s."), *GetPathName(), *Host->GetPathName());
		return;
	}
	DialogueListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_DropshipDelivery, this, &ThisClass::HandleDialogueAction);
	RoutedHosts = {Host};
	bDialogueRegistered = true;
	Host->NotifyReceiverReady();
}

void UTerDropshipComponent::UnregisterDialogueRoute()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DialogueRouteRetry);
		if (bDialogueRegistered)
		{
			if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
			{
				Playback->UnregisterReceiver(this);
			}
		}
	}
	DialogueListener.Unregister();
	RoutedHosts.Reset();
	bDialogueRegistered = false;
	bHasDialogueRequest = false;
}

void UTerDropshipComponent::HandleDialogueAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	UTerEventHostComponent* Host = RoutedHosts.Num() > 0 ? RoutedHosts[0].Get() : nullptr;
	if (!bDialogueRegistered || !IsValid(Host) || Request.CompletionOwner != this || Channel != Request.ActionTag
		|| Request.TargetActor != Host->GetOwner() || !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId)
		|| (bHasDialogueRequest && DialogueRequest.RequestId == Request.RequestId))
	{
		return;
	}
	// Dispatch data is borrowed; keep a copy across completion reentrancy.
	const FTerDialogueActionRequest RequestCopy = Request;
	const FTerEventDropshipPayload* Payload = RequestCopy.Payload.GetPtr<FTerEventDropshipPayload>();
	if (!Payload || RequestCopy.PayloadVersion != 1)
	{
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("DropshipDelivery requires FTerEventDropshipPayload version 1.")));
		return;
	}
	TArray<AActor*> Actors;
	FText Error;
	if (!Host->ResolveRole(Payload->DropshipRole, Actors, Error))
	{
		RejectDialogueAction(RequestCopy, Error);
		return;
	}
	if (Actors.Num() != 1 || Actors[0] != GetOwner())
	{
		RejectDialogueAction(RequestCopy, FText::FromString(FString::Printf(
			TEXT("Role '%s' must resolve to exactly this dropship (%s)."), *Payload->DropshipRole.Key.ToString(), *GetOwner()->GetName())));
		return;
	}
	if (bHasDialogueRequest)
	{
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("This dropship is already delivering for another dialogue request.")));
		return;
	}
	DialogueRequest = RequestCopy;
	bHasDialogueRequest = true;
	if (!StartDelivery())
	{
		bHasDialogueRequest = false;
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("The dropship could not start a delivery (already flying or missing its mesh).")));
	}
}

void UTerDropshipComponent::CompleteDialogueAction(bool bSucceeded, FText Error)
{
	if (!bHasDialogueRequest)
	{
		return;
	}
	bHasDialogueRequest = false;
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = DialogueRequest.SessionId;
	Completion.RequestId = DialogueRequest.RequestId;
	Completion.Status = bSucceeded ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = MoveTemp(Error);
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Dropship %s: completion was no longer tracked (%s)."), *GetPathName(), *Completion.RequestId.ToString());
		}
	}
}

void UTerDropshipComponent::RejectDialogueAction(const FTerDialogueActionRequest& Request, FText Error)
{
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = ETerDialogueActionStatus::Failed;
	Completion.Error = MoveTemp(Error);
	UE_LOG(LogTer, Warning, TEXT("Dropship %s: %s"), *GetPathName(), *Completion.Error.ToString());
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->CompleteReceiverActionWithResult(this, Completion);
	}
}

void UTerDropshipComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (bHasDialogueRequest && DialogueRequest.RequestId == Request.RequestId && DialogueRequest.SessionId == Request.SessionId)
	{
		// Cancellation is acknowledged by stopping the work, not by a completion.
		bHasDialogueRequest = false;
		CancelDelivery();
	}
}

void UTerDropshipComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (!bHasDialogueRequest || DialogueRequest.SessionId != SessionId)
	{
		return;
	}
	bHasDialogueRequest = false;
	// A normal end must not stop fire-and-forget work; a cancelled session stops the flight.
	if (bCancelled)
	{
		CancelDelivery();
	}
}
