#include "World/Event/TerEventHostComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialoguePlaybackPolicy.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LoadingScreenManager.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerEventCinematicReceiverComponent.h"
#include "World/Event/TerEventTransitionReceiverComponent.h"
#include "World/Event/TerEventReceiverComponent.h"
#include "World/Event/TerEventUIReceiverComponent.h"
#include "World/Event/TerEventTrainingReceiverComponent.h"
#include "World/Event/TerEventObjectiveReceiverComponent.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerEventHostComponent::UTerEventHostComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UTerEventHostComponent* UTerEventHostComponent::FindHostComponent(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return nullptr;
	}

	return Actor->FindComponentByClass<UTerEventHostComponent>();
}

void UTerEventHostComponent::BeginPlay()
{
	Super::BeginPlay();

	// A streaming level that is hidden and shown again routes EndPlay and BeginPlay to this same component.
	bEndingPlay = false;

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	// Blueprint preview simulation can call BeginPlay with authority, without a game instance.
	if (!IsValid(Owner) || !Owner->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
		return;
	}

	if (FindHostComponent(Owner) != this)
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: %s already has an event host component; this one stays inactive."),
			*GetPathName(), *Owner->GetPathName());
		return;
	}

	EventReceiver = Owner->FindComponentByClass<UTerEventReceiverComponent>();
	CinematicReceiver = Owner->FindComponentByClass<UTerEventCinematicReceiverComponent>();
	TransitionReceiver = Owner->FindComponentByClass<UTerEventTransitionReceiverComponent>();
	UIReceiver = Owner->FindComponentByClass<UTerEventUIReceiverComponent>();
	TrainingReceiver = Owner->FindComponentByClass<UTerEventTrainingReceiverComponent>();
	ObjectiveReceiver = Owner->FindComponentByClass<UTerEventObjectiveReceiverComponent>();
	if (!IsValid(EventReceiver) || !IsValid(CinematicReceiver))
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: the actor needs an Event Receiver and a Cinematic Receiver component; runtime initialization skipped."),
			*GetPathName());
		return;
	}

	if (bRecordCompletion)
	{
		TInlineComponentArray<UTerWorldProgressComponent*> ProgressComponents(Owner);
		if (ProgressComponents.Num() != 1)
		{
			UE_LOG(LogTer, Warning, TEXT("Event host %s: Record Completion needs exactly one World Progress component on the actor (found %d); runtime initialization skipped."),
				*GetPathName(), ProgressComponents.Num());
			return;
		}
		WorldProgress = ProgressComponents[0];
	}

	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!IsValid(Messages) || !IsValid(Playback))
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: message or Dialogue subsystem unavailable; runtime initialization skipped."), *GetPathName());
		return;
	}

	RuntimePolicy = NewObject<UTerDialoguePlaybackPolicy>(this);
	RuntimePolicy->bShowUI = false;
	RuntimePolicy->bHideHUDDuringSession = false;
	RuntimePolicy->bPublishSubtitles = true;
	if (IsValid(WorldProgress))
	{
		WorldProgress->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
	}
	ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
		TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	Owner->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleOwnerEndPlay);
	bInitialized = true;

	// World Progress may have resolved before this component began play; the delegate covers the later case.
	if (IsValid(WorldProgress) && WorldProgress->IsProgressReady())
	{
		HandleProgressResolved(WorldProgress->IsCompleted());
	}
	TryAutoStart();
}

void UTerEventHostComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownHost();
	Super::EndPlay(EndPlayReason);
}

void UTerEventHostComponent::HandleOwnerEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	ShutdownHost();
}

void UTerEventHostComponent::ShutdownHost()
{
	if (bEndingPlay)
	{
		return;
	}
	bEndingPlay = true;

	if (bInitialized)
	{
		bInitialized = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(AutoStartTimer);
		}
		StopOwnedSession();
		if (EventState == ETerEventHostState::Running)
		{
			EventState = ETerEventHostState::NotStarted;
		}
	}

	// Receivers unregister only after the session they serve has been cancelled.
	if (IsValid(EventReceiver))
	{
		EventReceiver->ShutdownReceiver();
	}
	if (IsValid(CinematicReceiver))
	{
		CinematicReceiver->ShutdownReceiver();
	}
	if (IsValid(TransitionReceiver))
	{
		TransitionReceiver->ShutdownReceiver();
	}
	if (IsValid(UIReceiver))
	{
		UIReceiver->ShutdownReceiver();
	}
	if (IsValid(TrainingReceiver))
	{
		TrainingReceiver->ShutdownReceiver();
	}
	if (IsValid(ObjectiveReceiver))
	{
		ObjectiveReceiver->ShutdownReceiver();
	}
	ResetListener.Unregister();
	if (IsValid(WorldProgress))
	{
		WorldProgress->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	}
	if (AActor* Owner = GetOwner())
	{
		Owner->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleOwnerEndPlay);
	}
	RuntimePolicy = nullptr;
}

bool UTerEventHostComponent::HasHostAuthority() const
{
	const AActor* Owner = GetOwner();
	return IsValid(Owner) && Owner->HasAuthority();
}

bool UTerEventHostComponent::CanStartEvent() const
{
	const AActor* Owner = GetOwner();
	if (!bInitialized || bEndingPlay || bStoppingSession || bHandlingWorldReset
		|| !HasHostAuthority() || Owner->IsActorBeingDestroyed()
		|| EventState == ETerEventHostState::Running || Script.IsNull())
	{
		return false;
	}

	if (!IsValid(EventReceiver) || !EventReceiver->IsReceiverReady()
		|| !IsValid(CinematicReceiver) || !CinematicReceiver->IsReceiverReady()
		|| (IsValid(TransitionReceiver) && !TransitionReceiver->IsReceiverReady())
		|| (IsValid(UIReceiver) && !UIReceiver->IsReceiverReady())
		|| (IsValid(TrainingReceiver) && !TrainingReceiver->IsReceiverReady())
		|| (IsValid(ObjectiveReceiver) && !ObjectiveReceiver->IsReceiverReady()))
	{
		return false;
	}

	if (!bRecordCompletion)
	{
		return true;
	}

	return IsValid(WorldProgress)
		&& WorldProgress->IsProgressReady()
		&& EventState != ETerEventHostState::Completed
		&& !WorldProgress->IsCompleted();
}

ETerEventHostState UTerEventHostComponent::GetEventState() const
{
	return EventState;
}

APlayerController* UTerEventHostComponent::ResolvePlayer(AActor* StartingPlayer) const
{
	if (!IsValid(StartingPlayer) || StartingPlayer->IsActorBeingDestroyed() || StartingPlayer->GetWorld() != GetWorld())
	{
		return nullptr;
	}

	APlayerController* Player = Cast<APlayerController>(StartingPlayer);
	if (const APawn* Pawn = Cast<APawn>(StartingPlayer))
	{
		Player = Cast<APlayerController>(Pawn->GetController());
	}
	if (!IsValid(Player) || Player->GetWorld() != GetWorld() || !Player->IsLocalController())
	{
		return nullptr;
	}
	return Player;
}

bool UTerEventHostComponent::StartEvent(AActor* StartingPlayer)
{
	if (!CanStartEvent())
	{
		return false;
	}

	APlayerController* Player = ResolvePlayer(StartingPlayer);
	UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!Player || !Playback)
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s requires a local player and Dialogue playback subsystem."), *GetPathName());
		return false;
	}

	UAbilitySystemComponent* PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
	if (!PlayerASC)
	{
		PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player->GetPawn());
	}
	if (PlayerASC && PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	if (!PlayerASC)
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: player has no ASC; automatic death cancellation is unavailable."),
			*GetPathName());
	}

	// Preparing belongs to Running too: no second request may enter during asynchronous loading.
	EventState = ETerEventHostState::Running;
	FTerDialoguePlayRequest Request;
	Request.Script = Script;
	Request.Policy = RuntimePolicy;
	Request.TargetActor = GetOwner();
	Request.Owner = this;
	Request.Player = Player;
	SessionPlayer = Player;
	SessionPlayerASC = PlayerASC;
	if (PlayerASC)
	{
		SessionPlayerDeathHandle = PlayerASC->RegisterGameplayTagEvent(
			TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::HandleSessionPlayerDeath);
	}
	ActiveSession = Playback->PlayDialogue(Request);
	if (!ActiveSession)
	{
		EventState = ETerEventHostState::NotStarted;
		UnbindSessionPlayer();
		UE_LOG(LogTer, Warning, TEXT("Event host %s: Dialogue request rejected."), *GetPathName());
		return false;
	}

	ActiveSession->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleSessionFinished);
	bAutoStartAttempted = true;
	GetWorld()->GetTimerManager().ClearTimer(AutoStartTimer);
	return true;
}

bool UTerEventHostComponent::OwnsRunningSession(FGuid SessionId) const
{
	return !bEndingPlay && !bStoppingSession && EventState == ETerEventHostState::Running
		&& ActiveSession && ActiveSession->RequestId == SessionId
		&& ActiveSession->State == ETerDialoguePlaybackState::Running;
}

APawn* UTerEventHostComponent::GetSessionPlayerPawn(FGuid SessionId) const
{
	const APlayerController* Player = SessionPlayer.Get();
	if (!OwnsRunningSession(SessionId) || !IsValid(Player))
	{
		return nullptr;
	}
	return Player->GetPawn();
}

APlayerController* UTerEventHostComponent::GetSessionPlayerController(FGuid SessionId) const
{
	if (!OwnsRunningSession(SessionId))
	{
		return nullptr;
	}
	return SessionPlayer.Get();
}

const TMap<FName, FTerEventRoleBinding>& UTerEventHostComponent::GetRoleBindings() const
{
	return RoleBindings;
}

void UTerEventHostComponent::EnsureCinematicSkipTimeout(float ReturnFadeDuration)
{
	if (RuntimePolicy)
	{
		// A skipped cinematic acknowledges only after the authored return fade and next-frame restoration.
		RuntimePolicy->SkipAcknowledgementTimeoutSeconds = FMath::Max(
			RuntimePolicy->SkipAcknowledgementTimeoutSeconds, ReturnFadeDuration + 2.0f);
	}
}

void UTerEventHostComponent::NotifyReceiverReady()
{
	// Receivers may begin play before or after this component; whichever comes last starts the event in BeginPlay.
	TryAutoStart();
}

bool UTerEventHostComponent::ResolveRole(const FTerEventRole& RoleReference, TArray<AActor*>& OutActors, FText& OutError) const
{
	OutActors.Reset();
	OutError = FText();
	const FTerEventRoleBinding* Binding = RoleBindings.Find(RoleReference.Key);
	if (RoleReference.Key.IsNone() || !Binding || Binding->Actors.IsEmpty())
	{
		OutError = FText::FromString(FString::Printf(TEXT("Role '%s' has no bound actors."), *RoleReference.Key.ToString()));
		return false;
	}

	for (AActor* Actor : Binding->Actors)
	{
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || Actor->GetWorld() != GetWorld())
		{
			OutActors.Reset();
			OutError = FText::FromString(FString::Printf(TEXT("Role '%s' has an invalid or foreign-world actor."), *RoleReference.Key.ToString()));
			return false;
		}
		OutActors.AddUnique(Actor);
	}
	return true;
}

void UTerEventHostComponent::StopOwnedSession()
{
	bStoppingSession = true;
	if (UWorld* World = GetWorld())
	{
		if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			Playback->StopDialoguesForOwner(this);
		}
	}
	if (ActiveSession)
	{
		ActiveSession->OnFinished.RemoveDynamic(this, &ThisClass::HandleSessionFinished);
		ActiveSession = nullptr;
	}
	UnbindSessionPlayer();
	bStoppingSession = false;
}

void UTerEventHostComponent::UnbindSessionPlayer()
{
	if (UAbilitySystemComponent* ASC = SessionPlayerASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
			.Remove(SessionPlayerDeathHandle);
	}
	SessionPlayerDeathHandle.Reset();
	SessionPlayerASC.Reset();
	SessionPlayer.Reset();
}

void UTerEventHostComponent::HandleSessionPlayerDeath(FGameplayTag Tag, int32 Count)
{
	if (Count <= 0 || bEndingPlay || bStoppingSession || EventState != ETerEventHostState::Running)
	{
		return;
	}

	const bool bHadSession = ActiveSession != nullptr;
	StopOwnedSession();
	if (bEndingPlay)
	{
		return;
	}

	EventState = ETerEventHostState::NotStarted;
	if (bHadSession)
	{
		OnSessionEnded.Broadcast(ETerEventSessionResult::Cancelled);
	}
}

void UTerEventHostComponent::HandleSessionFinished(ETerDialoguePlaybackState State, FText Error)
{
	if (bEndingPlay || bStoppingSession || !ActiveSession)
	{
		return;
	}

	ActiveSession->OnFinished.RemoveDynamic(this, &ThisClass::HandleSessionFinished);
	ActiveSession = nullptr;
	UnbindSessionPlayer();
	if (State != ETerDialoguePlaybackState::Completed)
	{
		EventState = ETerEventHostState::NotStarted;
		if (State == ETerDialoguePlaybackState::Failed)
		{
			UE_LOG(LogTer, Warning, TEXT("Event host %s failed: %s"), *GetPathName(), *Error.ToString());
			OnSessionEnded.Broadcast(ETerEventSessionResult::Failed);
		}
		else
		{
			OnSessionEnded.Broadcast(ETerEventSessionResult::Cancelled);
		}
		return;
	}

	EventState = ETerEventHostState::Completed;
	if (bRecordCompletion && (!IsValid(WorldProgress) || !WorldProgress->RecordCompleted()))
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s completed but could not record persistent completion."), *GetPathName());
	}

	if (!bEndingPlay)
	{
		OnSessionEnded.Broadcast(ETerEventSessionResult::Completed);
	}
}

void UTerEventHostComponent::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasHostAuthority() || bEndingPlay || bStoppingSession || bHandlingWorldReset)
	{
		return;
	}

	// A reset callback cannot restart the Script before other reset listeners have restored their actors.
	TGuardValue<bool> ResetGuard(bHandlingWorldReset, true);
	const bool bHadSession = EventState == ETerEventHostState::Running && ActiveSession != nullptr;
	StopOwnedSession();
	if (bEndingPlay)
	{
		return;
	}

	EventState = ETerEventHostState::NotStarted;
	// Auto start is once per level lifetime. Explicit starts still honor saved completion.
	if (bHadSession)
	{
		OnSessionEnded.Broadcast(ETerEventSessionResult::Cancelled);
	}
}

void UTerEventHostComponent::HandleProgressResolved(bool bCompleted)
{
	if (!bInitialized || bEndingPlay || bStoppingSession)
	{
		return;
	}

	bool bCancelledSession = false;
	if (bRecordCompletion && bCompleted)
	{
		bCancelledSession = EventState == ETerEventHostState::Running && ActiveSession != nullptr;
		StopOwnedSession();
		if (bEndingPlay)
		{
			return;
		}

		EventState = ETerEventHostState::Completed;
	}
	else if (EventState == ETerEventHostState::Completed && bRecordCompletion)
	{
		EventState = ETerEventHostState::NotStarted;
	}
	TryAutoStart();
	if (bCancelledSession && !bEndingPlay)
	{
		// External progress completes the host, but the interrupted Script did not complete itself.
		OnSessionEnded.Broadcast(ETerEventSessionResult::Cancelled);
	}
}

void UTerEventHostComponent::TryAutoStart()
{
	if (!bAutoStart || bAutoStartAttempted || bAutoStartStopped || !bInitialized || bEndingPlay || bStoppingSession)
	{
		return;
	}

	FTimerManager& Timers = GetWorld()->GetTimerManager();
	const bool bRecordedCompletion = bRecordCompletion
		&& IsValid(WorldProgress)
		&& WorldProgress->IsProgressReady()
		&& WorldProgress->IsCompleted();
	if (EventState == ETerEventHostState::Running || bRecordedCompletion)
	{
		bAutoStartAttempted = true;
		Timers.ClearTimer(AutoStartTimer);
		return;
	}

	if (Script.IsNull())
	{
		bAutoStartStopped = true;
		Timers.ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped because Script is empty."), *GetPathName());
		return;
	}

	// Sibling receivers may begin play before or after this component; wait for them, stop only on a real failure.
	const bool bEventReceiverFailed = !IsValid(EventReceiver)
		|| (EventReceiver->HasBegunPlay() && !EventReceiver->IsReceiverReady());
	const bool bCinematicReceiverFailed = !IsValid(CinematicReceiver)
		|| (CinematicReceiver->HasBegunPlay() && !CinematicReceiver->IsReceiverReady());
	const bool bTransitionReceiverFailed = IsValid(TransitionReceiver)
		&& TransitionReceiver->HasBegunPlay() && !TransitionReceiver->IsReceiverReady();
	const bool bUIReceiverFailed = IsValid(UIReceiver)
		&& UIReceiver->HasBegunPlay() && !UIReceiver->IsReceiverReady();
	const bool bTrainingReceiverFailed = IsValid(TrainingReceiver)
		&& TrainingReceiver->HasBegunPlay() && !TrainingReceiver->IsReceiverReady();
	const bool bObjectiveReceiverFailed = IsValid(ObjectiveReceiver)
		&& ObjectiveReceiver->HasBegunPlay() && !ObjectiveReceiver->IsReceiverReady();
	if (bEventReceiverFailed || bCinematicReceiverFailed || bTransitionReceiverFailed
		|| bUIReceiverFailed || bTrainingReceiverFailed || bObjectiveReceiverFailed)
	{
		bAutoStartStopped = true;
		Timers.ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped because Receiver registration failed."), *GetPathName());
		return;
	}

	if (!Timers.IsTimerActive(AutoStartTimer))
	{
		Timers.SetTimer(AutoStartTimer, this, &ThisClass::TryAutoStart, 0.1f, true);
	}
	if (bRecordCompletion && (!IsValid(WorldProgress) || !WorldProgress->IsProgressReady()))
	{
		return;
	}

	UGameInstance* Instance = GetWorld()->GetGameInstance();
	const ULoadingScreenManager* Loading = Instance ? Instance->GetSubsystem<ULoadingScreenManager>() : nullptr;
	if (Loading && Loading->GetLoadingScreenDisplayStatus())
	{
		return;
	}
	APlayerController* Player = nullptr;
	if (Instance)
	{
		Player = Instance->GetFirstLocalPlayerController(GetWorld());
	}
	if (!ResolvePlayer(Player))
	{
		return;
	}

	if (CanStartEvent() && !StartEvent(Player))
	{
		// A valid player and ready receiver reached Playback, which permanently rejected this request.
		bAutoStartStopped = true;
		Timers.ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped after Dialogue request rejection."), *GetPathName());
	}
}
