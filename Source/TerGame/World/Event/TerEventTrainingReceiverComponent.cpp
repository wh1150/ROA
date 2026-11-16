#include "World/Event/TerEventTrainingReceiverComponent.h"

#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "QTE/TerQTEGate.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventTrainingDummy.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventTrainingReceiverComponent::UTerEventTrainingReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventTrainingReceiverComponent::BeginPlay()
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
	
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_TrainingDemo);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		UE_LOG(LogTer, Warning, TEXT("Training Receiver registration failed: %s"), *GetPathName());
		return;
	}
	
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
	ActionListener = Messages.RegisterListener(TerEventTags::Action_TrainingDemo, this, &ThisClass::HandleAction);
	CueListener = Messages.RegisterListener(TerQTETags::Message_Cue, this, &ThisClass::HandleCue);
	DefenseListener = Messages.RegisterListener(TerCombatGameplayTags::Message_Defense, this, &ThisClass::HandleDefense);
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);

	Host->NotifyReceiverReady();
}

bool UTerEventTrainingReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

void UTerEventTrainingReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventTrainingReceiverComponent::ShutdownReceiver()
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
	CueListener.Unregister();
	DefenseListener.Unregister();
	ResetListener.Unregister();
	ClearAll();
	Host = nullptr;
}

void UTerEventTrainingReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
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
	const FTerEventTrainingDemoPayload* Payload = Copy.Payload.GetPtr<FTerEventTrainingDemoPayload>();
	APawn* Player = Host->GetSessionPlayerPawn(Copy.SessionId);
	if (!Payload || Copy.PayloadVersion != 1 || !IsValid(Player) || Payload->MaxAttempts < 1
		|| !Payload->CueTag.IsValid() || !Payload->InputTag.IsValid() || Payload->AttackId.IsNone()
		|| (Payload->ExpectedResult != ETerDamageDefenseResult::Dodged
			&& Payload->ExpectedResult != ETerDamageDefenseResult::PerfectGuard))
	{
		Complete(Copy, false, FText::FromString(TEXT("TrainingDemo requires version 1, a player, AttackId, CueTag, InputTag, MaxAttempts >= 1 and ExpectedResult Dodged or PerfectGuard.")));
		return;
	}
	// A Forget invocation would keep the dummy and the time stop alive after its session released them.
	if (!Copy.bWaitForCompletion)
	{
		Complete(Copy, false, FText::FromString(TEXT("TrainingDemo requires WaitForCompletion.")));
		return;
	}
	TArray<AActor*> Actors;
	FText RoleError;
	if (!Host->ResolveRole(Payload->DummyRole, Actors, RoleError))
	{
		Complete(Copy, false, RoleError);
		return;
	}
	AActor* DummyActor = Actors.Num() == 1 ? Actors[0] : nullptr;
	ITerEventTrainingDummy* Dummy = Cast<ITerEventTrainingDummy>(DummyActor);
	if (!Dummy)
	{
		Complete(Copy, false, FText::FromString(FString::Printf(
			TEXT("TrainingDemo role '%s' must bind exactly one training dummy."), *Payload->DummyRole.Key.ToString())));
		return;
	}
	if (!Dummy->HasTrainingAttack(Payload->AttackId))
	{
		Complete(Copy, false, FText::FromString(FString::Printf(
			TEXT("TrainingDemo: dummy '%s' has no attack '%s'."), *DummyActor->GetName(), *Payload->AttackId.ToString())));
		return;
	}
	for (const TPair<FGuid, FTerEventTrainingOperation>& Pair : Operations)
	{
		if (Pair.Value.Dummy.Get() == DummyActor)
		{
			Complete(Copy, false, FText::FromString(TEXT("TrainingDemo: the dummy is already running another demonstration.")));
			return;
		}
	}

	FTerEventTrainingOperation& Operation = Operations.Add(Copy.RequestId);
	Operation.Request = Copy;
	Operation.Payload = *Payload;
	Operation.Dummy = DummyActor;
	Operation.Player = Player;
	Operation.Gate = NewObject<UTerQTEGate>(this);
	Operation.EndedHandle = Dummy->OnTrainingAttackEnded().AddUObject(this, &ThisClass::HandleAttackEnded, Copy.RequestId);
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	StartAttempt(Copy.RequestId);
}

void UTerEventTrainingReceiverComponent::StartAttempt(FGuid RequestId)
{
	FTerEventTrainingOperation* Operation = Operations.Find(RequestId);
	if (!Operation || !IsReceiverReady())
	{
		return;
	}
	ITerEventTrainingDummy* Dummy = Cast<ITerEventTrainingDummy>(Operation->Dummy.Get());
	APawn* Player = Operation->Player.Get();
	if (!Dummy || !IsValid(Player))
	{
		Fail(RequestId, FText::FromString(TEXT("TrainingDemo: the dummy or the player is gone.")), false);
		return;
	}
	if (Dummy->IsTrainingAttackActive())
	{
		// A previous demonstration's attack is still finishing; wait without spending an attempt.
		ScheduleAttempt(RequestId, Dummy->GetTrainingRetryDelay());
		return;
	}
	++Operation->Attempts;
	Operation->bCueHandled = false;
	Operation->bAttackRunning = true;
	const FName AttackId = Operation->Payload.AttackId;
	if (!Dummy->StartTrainingAttack(AttackId, Player))
	{
		// A synchronous end broadcast may already have handled (or removed) this attempt.
		const FTerEventTrainingOperation* Current = Operations.Find(RequestId);
		if (Current && Current->bAttackRunning)
		{
			UE_LOG(LogTer, Warning, TEXT("TrainingDemo %s: dummy could not start attack '%s'."),
				*RequestId.ToString(), *AttackId.ToString());
			HandleAttackEnded(true, RequestId);
		}
	}
}

void UTerEventTrainingReceiverComponent::HandleCue(FGameplayTag Channel, const FTerQTECueMessage& Message)
{
	if (!IsReceiverReady() || !IsValid(Message.Actor))
	{
		return;
	}
	for (TPair<FGuid, FTerEventTrainingOperation>& Pair : Operations)
	{
		FTerEventTrainingOperation& Operation = Pair.Value;
		if (Operation.Dummy.Get() != Message.Actor || Operation.Payload.CueTag != Message.CueTag
			|| !Operation.bAttackRunning || Operation.bCueHandled)
		{
			continue;
		}
		Operation.bCueHandled = true;
		FTerQTEGateParams Params;
		Params.Player = Operation.Player.Get();
		Params.InputTag = Operation.Payload.InputTag;
		Params.PromptId = Operation.Payload.PromptId;
		Params.FreezeActors.Add(Message.Actor);
		const FGuid RequestId = Pair.Key;
		UTerQTEGate* Gate = Operation.Gate;
		if (!Gate || !Gate->Start(Params, FSimpleDelegate()))
		{
			Fail(RequestId, FText::FromString(TEXT("TrainingDemo: the QTE gate could not start (player ability system or time control missing).")), true);
		}
		return;
	}
}

void UTerEventTrainingReceiverComponent::HandleDefense(FGameplayTag Channel, const FTerCombatDefenseMessage& Message)
{
	if (!IsReceiverReady() || !IsValid(Message.Attacker))
	{
		return;
	}
	for (const TPair<FGuid, FTerEventTrainingOperation>& Pair : Operations)
	{
		const FTerEventTrainingOperation& Operation = Pair.Value;
		if (Operation.Dummy.Get() == Message.Attacker && Operation.Player.Get() == Message.Defender
			&& Operation.Payload.ExpectedResult == Message.DefenseResult)
		{
			const FGuid RequestId = Pair.Key;
			const FTerDialogueActionRequest Request = Operation.Request;
			// The demonstrated attack finishes on its own; only this demo's state is released.
			Cleanup(RequestId, false);
			Complete(Request, true);
			return;
		}
	}
}

void UTerEventTrainingReceiverComponent::HandleAttackEnded(bool bCancelled, FGuid RequestId)
{
	FTerEventTrainingOperation* Operation = Operations.Find(RequestId);
	if (!Operation || !Operation->bAttackRunning)
	{
		return;
	}
	Operation->bAttackRunning = false;
	if (UTerQTEGate* Gate = Operation->Gate)
	{
		// Hiding the prompt notifies listeners synchronously; re-find the operation afterwards.
		Gate->Cancel();
		Operation = Operations.Find(RequestId);
		if (!Operation)
		{
			return;
		}
	}
	if (Operation->Attempts >= Operation->Payload.MaxAttempts)
	{
		const FText Error = FText::FromString(FString::Printf(
			TEXT("TrainingDemo: no %s against the dummy after %d attempt(s)."),
			*UEnum::GetValueAsString(Operation->Payload.ExpectedResult), Operation->Attempts));
		Fail(RequestId, Error, false);
		return;
	}
	const ITerEventTrainingDummy* Dummy = Cast<ITerEventTrainingDummy>(Operation->Dummy.Get());
	// Never restart inside the dummy's ability end callback.
	ScheduleAttempt(RequestId, Dummy ? Dummy->GetTrainingRetryDelay() : 0.0f);
}

void UTerEventTrainingReceiverComponent::ScheduleAttempt(FGuid RequestId, float Delay)
{
	FTerEventTrainingOperation* Operation = Operations.Find(RequestId);
	UWorld* World = GetWorld();
	if (!Operation || !World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	const FTimerDelegate Retry = FTimerDelegate::CreateUObject(this, &ThisClass::StartAttempt, RequestId);
	if (FMath::IsFinite(Delay) && Delay > 0.0f)
	{
		Timers.SetTimer(Operation->RetryTimer, Retry, Delay, false);
	}
	else
	{
		Operation->RetryTimer = Timers.SetTimerForNextTick(Retry);
	}
}

void UTerEventTrainingReceiverComponent::Fail(FGuid RequestId, const FText& Error, bool bStopDummy)
{
	const FTerEventTrainingOperation* Operation = Operations.Find(RequestId);
	if (!Operation)
	{
		return;
	}
	const FTerDialogueActionRequest Request = Operation->Request;
	Cleanup(RequestId, bStopDummy);
	Complete(Request, false, Error);
}

void UTerEventTrainingReceiverComponent::Cleanup(FGuid RequestId, bool bStopDummy)
{
	FTerEventTrainingOperation Operation;
	if (!Operations.RemoveAndCopyValue(RequestId, Operation))
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Operation.RetryTimer);
	}
	if (Operation.Gate)
	{
		Operation.Gate->Cancel();
	}
	if (ITerEventTrainingDummy* Dummy = Cast<ITerEventTrainingDummy>(Operation.Dummy.Get()))
	{
		// Unbind first: stopping broadcasts the end of the attack synchronously.
		Dummy->OnTrainingAttackEnded().Remove(Operation.EndedHandle);
		if (bStopDummy)
		{
			Dummy->StopTrainingAttack();
		}
	}
	APawn* Player = Operation.Player.Get();
	bool bStillObserved = false;
	for (const TPair<FGuid, FTerEventTrainingOperation>& Pair : Operations)
	{
		bStillObserved |= Pair.Value.Player.Get() == Player;
	}
	if (IsValid(Player) && !bStillObserved)
	{
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
}

void UTerEventTrainingReceiverComponent::ClearAll()
{
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (const FGuid& Id : Ids)
	{
		Cleanup(Id, true);
	}
}

void UTerEventTrainingReceiverComponent::Complete(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error)
{
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("TrainingDemo request %s: %s"), *Request.RequestId.ToString(), *Error.ToString());
	}
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = Error;
	if (UWorld* World = GetWorld())
	{
		if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			if (!Playback->CompleteReceiverActionWithResult(this, Completion))
			{
				UE_LOG(LogTer, Verbose, TEXT("TrainingDemo completion rejected: %s"), *Request.RequestId.ToString());
			}
		}
	}
}

void UTerEventTrainingReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	const FTerEventTrainingOperation* Operation = Operations.Find(Request.RequestId);
	if (Operation && Operation->Request.SessionId == Request.SessionId)
	{
		Cleanup(Request.RequestId, true);
	}
}

void UTerEventTrainingReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	// WaitForCompletion is required, so a normal Release has nothing left; clear defensively either way.
	TArray<FGuid> Ids;
	Operations.GetKeys(Ids);
	for (const FGuid& Id : Ids)
	{
		const FTerEventTrainingOperation* Operation = Operations.Find(Id);
		if (Operation && Operation->Request.SessionId == SessionId)
		{
			Cleanup(Id, true);
		}
	}
}

void UTerEventTrainingReceiverComponent::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld())
	{
		ClearAll();
	}
}

void UTerEventTrainingReceiverComponent::HandlePlayerEndPlay(AActor* Player, EEndPlayReason::Type Reason)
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
