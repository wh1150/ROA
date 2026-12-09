#include "World/Event/TerEventUIReceiverComponent.h"

#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameModes/TerGameMode.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/TerControlHintMessage.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerProfileSubsystem.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventUIPayload.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventUIReceiverComponent::UTerEventUIReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventUIReceiverComponent::BeginPlay()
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
	ActionListener = Messages.RegisterListener(TerEventTags::Action_ShowPopup, this, &ThisClass::HandleAction);
	HintActionListener = Messages.RegisterListener(TerEventTags::Action_ShowHint, this, &ThisClass::HandleAction);
	FeatureLockListener = Messages.RegisterListener(
		TerEventTags::Action_FeatureLock, this, &ThisClass::HandleAction);
	FeatureUnlockListener = Messages.RegisterListener(
		TerEventTags::Action_FeatureUnlock, this, &ThisClass::HandleAction);
	DeathOutcomeListener = Messages.RegisterListener(
		TerEventTags::Action_DeathOutcome, this, &ThisClass::HandleAction);
	ProfileUnlockListener = Messages.RegisterListener(
		TerEventTags::Action_ProfileUnlock, this, &ThisClass::HandleAction);
	AckListener = Messages.RegisterListener(TerPlayerTags::Message_Popup_Acknowledged, this, &ThisClass::HandleAcknowledged);
	ClosedListener = Messages.RegisterListener(TerPlayerTags::Message_Popup_Closed, this, &ThisClass::HandleClosed);
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_ShowPopup);
	Tags.AddTag(TerEventTags::Action_ShowHint);
	Tags.AddTag(TerEventTags::Action_FeatureLock);
	Tags.AddTag(TerEventTags::Action_FeatureUnlock);
	Tags.AddTag(TerEventTags::Action_DeathOutcome);
	Tags.AddTag(TerEventTags::Action_ProfileUnlock);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		ActionListener.Unregister();
		HintActionListener.Unregister();
		FeatureLockListener.Unregister();
		FeatureUnlockListener.Unregister();
		DeathOutcomeListener.Unregister();
		ProfileUnlockListener.Unregister();
		AckListener.Unregister();
		ClosedListener.Unregister();
		ResetListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("UI Receiver registration failed: %s"), *GetPathName());
		return;
	}
	Host->NotifyReceiverReady();
}

bool UTerEventUIReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

void UTerEventUIReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventUIReceiverComponent::ShutdownReceiver()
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
	HintActionListener.Unregister();
	FeatureLockListener.Unregister();
	FeatureUnlockListener.Unregister();
	DeathOutcomeListener.Unregister();
	ProfileUnlockListener.Unregister();
	AckListener.Unregister();
	ClosedListener.Unregister();
	ResetListener.Unregister();
	ClearAll();
	Host = nullptr;
}

void UTerEventUIReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !IsValid(Host) || !GetOwner()->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != GetOwner()
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId) || Channel != Request.ActionTag
		|| Operations.Contains(Request.RequestId) || PendingUnlocks.Contains(Request.RequestId))
	{
		return;
	}
	const FTerDialogueActionRequest Copy = Request;
	if (Channel == TerEventTags::Action_ShowHint)
	{
		HandleShowHint(Copy);
		return;
	}
	if (Channel == TerEventTags::Action_FeatureLock || Channel == TerEventTags::Action_FeatureUnlock)
	{
		HandleFeatureLock(Copy);
		return;
	}
	if (Channel == TerEventTags::Action_DeathOutcome)
	{
		HandleDeathOutcome(Copy);
		return;
	}
	if (Channel == TerEventTags::Action_ProfileUnlock)
	{
		HandleProfileUnlock(Copy);
		return;
	}
	const FTerEventShowPopupPayload* Payload = Copy.Payload.GetPtr<FTerEventShowPopupPayload>();
	ATerPlayerController* Player = Cast<ATerPlayerController>(Host->GetSessionPlayerController(Copy.SessionId));
	if (Copy.PayloadVersion != 1 || !Payload || Payload->PopupId.IsNone()
		|| !Copy.bWaitForCompletion || !IsValid(Player) || !Player->IsLocalController())
	{
		Finish(Copy, false, FText::FromString(TEXT("ShowPopup requires version 1, PopupId, a local player and WaitForCompletion.")));
		return;
	}

	FTerEventPopupOperation Operation;
	Operation.Request = Copy;
	Operation.Presentation.PlayerController = Player;
	Operation.Presentation.SessionId = Copy.SessionId;
	Operation.Presentation.RequestId = Copy.RequestId;
	Operation.Presentation.PopupId = Payload->PopupId;
	Operation.Presentation.bVisible = true;
	Operations.Add(Copy.RequestId, Operation);
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	// Never retain a map reference across a message: UI can close, cancel or reset synchronously.
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Popup_Presentation, Operation.Presentation);
	FTerEventPopupOperation* Stored = Operations.Find(Copy.RequestId);
	if (!Stored)
	{
		return;
	}
	Stored->bDispatching = false;
	if (!Stored->bAcknowledged)
	{
		UE_LOG(LogTer, Warning, TEXT("ShowPopup '%s': no synchronous widget acknowledgement; completing without pause. Request %s"),
			*Operation.Presentation.PopupId.ToString(), *Copy.RequestId.ToString());
		Finish(Copy, true);
		return;
	}
	if (!Player->AcquirePopupPause(Copy.RequestId))
	{
		if (Operations.Contains(Copy.RequestId))
		{
			Finish(Copy, false, FText::FromString(TEXT("ShowPopup could not acquire player pause.")));
		}
		return;
	}
	// Pause callbacks may also cancel this operation.
	if (!Operations.Contains(Copy.RequestId))
	{
		Player->ReleasePopupPause(Copy.RequestId);
	}
}

void UTerEventUIReceiverComponent::HandleShowHint(const FTerDialogueActionRequest& Request)
{
	const FTerEventShowHintPayload* Payload = Request.Payload.GetPtr<FTerEventShowHintPayload>();
	APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	if (Request.PayloadVersion != 1 || !Payload || !IsValid(Player) || !Player->IsLocalController())
	{
		Finish(Request, false, FText::FromString(TEXT("ShowHint requires version 1 and a local player.")));
		return;
	}

	// The hint widget answers nothing; a missing widget only drops the hint.
	FTerControlHintMessage Message;
	Message.PlayerController = Player;
	Message.HintId = Payload->HintId;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_ControlHint, Message);
	Finish(Request, true);
}

void UTerEventUIReceiverComponent::HandleFeatureLock(const FTerDialogueActionRequest& Request)
{
	const FTerEventFeatureLockPayload* Payload = Request.Payload.GetPtr<FTerEventFeatureLockPayload>();
	if (Request.PayloadVersion != 1 || !Payload || !Payload->Feature.IsValid())
	{
		Finish(Request, false, FText::FromString(TEXT("Feature Lock/Unlock requires a version 1 payload with Feature.")));
		return;
	}

	APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	ATerPlayerState* PlayerState = IsValid(Player) && Player->IsLocalController()
		? Player->GetPlayerState<ATerPlayerState>()
		: nullptr;
	UTerFeatureAccessComponent* FeatureAccess = IsValid(PlayerState) && PlayerState->HasAuthority()
		? PlayerState->FindComponentByClass<UTerFeatureAccessComponent>()
		: nullptr;
	if (!FeatureAccess)
	{
		Finish(Request, false, FText::FromString(TEXT("Feature Lock/Unlock requires a local authority PlayerState.")));
		return;
	}

	const FGameplayTagContainer Feature(Payload->Feature);
	if (Request.ActionTag == TerEventTags::Action_FeatureLock)
	{
		FeatureAccess->LockFeatures(Feature);
	}
	else
	{
		FeatureAccess->UnlockFeatures(Feature);
	}

	Finish(Request, true);
}

void UTerEventUIReceiverComponent::HandleDeathOutcome(const FTerDialogueActionRequest& Request)
{
	const FTerEventDeathOutcomePayload* Payload = Request.Payload.GetPtr<FTerEventDeathOutcomePayload>();
	if (Request.PayloadVersion != 1 || !Payload
		|| (Payload->Outcome != ETerDeathOutcome::Respawn && Payload->Outcome != ETerDeathOutcome::ReturnToTitle))
	{
		Finish(Request, false, FText::FromString(TEXT("DeathOutcome requires a version 1 payload with a valid Outcome.")));
		return;
	}

	APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	ATerPlayerState* PlayerState = nullptr;
	if (IsValid(Player) && Player->IsLocalController())
	{
		PlayerState = Player->GetPlayerState<ATerPlayerState>();
	}
	if (!IsValid(PlayerState) || !PlayerState->HasAuthority())
	{
		Finish(Request, false, FText::FromString(TEXT("DeathOutcome requires a local authority PlayerState.")));
		return;
	}

	ATerGameMode* GameMode = GetWorld()->GetAuthGameMode<ATerGameMode>();
	if (!IsValid(GameMode) || !GameMode->HasAuthority())
	{
		Finish(Request, false, FText::FromString(TEXT("DeathOutcome requires an authority TerGameMode.")));
		return;
	}

	GameMode->SetDeathOutcome(Payload->Outcome);
	Finish(Request, true);
}

void UTerEventUIReceiverComponent::HandleProfileUnlock(const FTerDialogueActionRequest& Request)
{
	const FTerEventProfileUnlockPayload* Payload = Request.Payload.GetPtr<FTerEventProfileUnlockPayload>();
	if (Request.PayloadVersion != 1 || !Payload || !Payload->Unlock.IsValid() || !Request.bWaitForCompletion)
	{
		Finish(Request, false, FText::FromString(TEXT("Profile.Unlock requires WaitForCompletion and a version 1 payload with Unlock.")));
		return;
	}

	const APlayerController* Player = Host->GetSessionPlayerController(Request.SessionId);
	if (!IsValid(Player) || !Player->IsLocalController())
	{
		Finish(Request, false, FText::FromString(TEXT("Profile.Unlock requires a local player.")));
		return;
	}

	UTerProfileSubsystem* Profile = GetWorld()->GetGameInstance()->GetSubsystem<UTerProfileSubsystem>();
	if (!Profile)
	{
		Finish(Request, false, FText::FromString(TEXT("Profile.Unlock requires the profile subsystem.")));
		return;
	}

	// Track before requesting: an existing unlock completes synchronously.
	const FGuid RequestId = Request.RequestId;
	PendingUnlocks.Add(RequestId, Request);
	const bool bAccepted = Profile->RequestUnlock(Payload->Unlock,
		FTerProfileSaveCompleted::CreateWeakLambda(this, [this, RequestId](const bool bSuccess)
		{
			HandleProfileUnlockCompleted(RequestId, bSuccess);
		}));
	if (!bAccepted && PendingUnlocks.Remove(RequestId) > 0)
	{
		Finish(Request, false, FText::FromString(TEXT("Profile.Unlock was rejected (profile not ready or another write in flight).")));
	}
}

void UTerEventUIReceiverComponent::HandleProfileUnlockCompleted(const FGuid RequestId, const bool bSuccess)
{
	FTerDialogueActionRequest Request;
	if (!PendingUnlocks.RemoveAndCopyValue(RequestId, Request))
	{
		return;
	}

	if (!bSuccess)
	{
		Finish(Request, false, FText::FromString(TEXT("Profile.Unlock could not write the profile slot.")));
		return;
	}

	Finish(Request, true);
}

void UTerEventUIReceiverComponent::UnbindPlayerIfIdle(ATerPlayerController* Player)
{
	if (!IsValid(Player))
	{
		return;
	}
	for (const auto& Pair : Operations)
	{
		if (Pair.Value.Presentation.PlayerController == Player)
		{
			return;
		}
	}
	Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
}

bool UTerEventUIReceiverComponent::Matches(const FTerPopupResponseMessage& Message) const
{
	const FTerEventPopupOperation* Operation = Operations.Find(Message.RequestId);
	return Operation && Operation->Request.SessionId == Message.SessionId
		&& Message.PlayerController && Message.PlayerController->GetWorld() == GetWorld()
		&& Operation->Presentation.PlayerController == Message.PlayerController;
}

void UTerEventUIReceiverComponent::HandleAcknowledged(FGameplayTag Channel, const FTerPopupResponseMessage& Message)
{
	if (Matches(Message))
	{
		FTerEventPopupOperation& Operation = Operations.FindChecked(Message.RequestId);
		if (Operation.bDispatching)
		{
			Operation.bAcknowledged = true;
		}
	}
}

void UTerEventUIReceiverComponent::HandleClosed(FGameplayTag Channel, const FTerPopupResponseMessage& Message)
{
	if (Matches(Message))
	{
		const FTerEventPopupOperation Operation = Operations.FindChecked(Message.RequestId);
		if (Operation.bAcknowledged)
		{
			Finish(Operation.Request, true);
		}
	}
}

void UTerEventUIReceiverComponent::Cleanup(FGuid RequestId)
{
	FTerEventPopupOperation Operation;
	if (!Operations.RemoveAndCopyValue(RequestId, Operation))
	{
		return;
	}
	ATerPlayerController* Player = Cast<ATerPlayerController>(Operation.Presentation.PlayerController);
	UnbindPlayerIfIdle(Player);
	Operation.Presentation.bVisible = false;
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Popup_Presentation, Operation.Presentation);
	}
	if (IsValid(Player))
	{
		Player->ReleasePopupPause(RequestId);
	}
}

void UTerEventUIReceiverComponent::Finish(FTerDialogueActionRequest Request, bool bSuccess, const FText& Error)
{
	Cleanup(Request.RequestId);
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("UI action request %s: %s"), *Request.RequestId.ToString(), *Error.ToString());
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
				UE_LOG(LogTer, Verbose, TEXT("UI action completion rejected: %s"), *Request.RequestId.ToString());
			}
		}
	}
}

void UTerEventUIReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	const FTerDialogueActionRequest* PendingUnlock = PendingUnlocks.Find(Request.RequestId);
	if (PendingUnlock && PendingUnlock->SessionId == Request.SessionId)
	{
		PendingUnlocks.Remove(Request.RequestId);
	}

	const FTerEventPopupOperation* Operation = Operations.Find(Request.RequestId);
	if (Operation && Operation->Request.SessionId == Request.SessionId)
	{
		Cleanup(Request.RequestId);
	}
}

void UTerEventUIReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (bCancelled)
	{
		for (auto It = PendingUnlocks.CreateIterator(); It; ++It)
		{
			if (It.Value().SessionId == SessionId)
			{
				It.RemoveCurrent();
			}
		}

		TArray<FGuid> Ids;
		Operations.GetKeys(Ids);
		for (FGuid Id : Ids)
		{
			const FTerEventPopupOperation* Operation = Operations.Find(Id);
			if (Operation && Operation->Request.SessionId == SessionId)
			{
				Cleanup(Id);
			}
		}
	}
}

void UTerEventUIReceiverComponent::ClearAll()
{
	PendingUnlocks.Reset();

	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		Cleanup(Id);
	}
}

void UTerEventUIReceiverComponent::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld())
	{
		ClearAll();
	}
}

void UTerEventUIReceiverComponent::HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason)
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
