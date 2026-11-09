#include "World/Event/TerEventHost.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialoguePlaybackPolicy.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Event/TerEventReceiverComponent.h"
#include "World/Event/TerEventCinematicReceiverComponent.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

ATerEventHost::ATerEventHost()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	WorldProgress = CreateDefaultSubobject<UTerWorldProgressComponent>(TEXT("WorldProgress"));
	EventReceiver = CreateDefaultSubobject<UTerEventReceiverComponent>(TEXT("EventReceiver"));
	CinematicReceiver = CreateDefaultSubobject<UTerEventCinematicReceiverComponent>(TEXT("CinematicReceiver"));
}

void ATerEventHost::BeginPlay()
{
	UWorld* World = GetWorld();
	// Blueprint preview simulation can call BeginPlay with authority, without a game instance.
	if (HasAuthority() && World
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE))
	{
		UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
		UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
		if (IsValid(Messages) && IsValid(Playback))
		{
			RuntimePolicy = NewObject<UTerDialoguePlaybackPolicy>(this);
			RuntimePolicy->bShowUI = false;
			RuntimePolicy->bHideHUDDuringSession = false;
			RuntimePolicy->bPublishSubtitles = true;
			WorldProgress->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
			ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
				TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
			bInitialized = true;
		}
		else
		{
			UE_LOG(LogTer, Warning, TEXT("Event host %s: message or Dialogue subsystem unavailable; runtime initialization skipped."), *GetPathName());
		}
	}

	Super::BeginPlay();
	if (!bInitialized || !HasAuthority() || bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}

	if (WorldProgress->IsProgressReady())
	{
		HandleProgressResolved(WorldProgress->IsCompleted());
	}
	TryAutoStart();
}

void ATerEventHost::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	if (bInitialized)
	{
		bInitialized = false;
		GetWorldTimerManager().ClearTimer(AutoStartTimer);
		StopOwnedSession();
	}
	EventReceiver->ShutdownReceiver();
	CinematicReceiver->ShutdownReceiver();
	ResetListener.Unregister();
	WorldProgress->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	RuntimePolicy = nullptr;
	Super::EndPlay(EndPlayReason);
}

bool ATerEventHost::CanStartEvent() const
{
	if (!HasAuthority() || !bInitialized || bEndingPlay || bStoppingSession || IsActorBeingDestroyed()
		|| EventState == ETerEventHostState::Running || Script.IsNull()
		|| !EventReceiver->IsReceiverReady() || !CinematicReceiver->IsReceiverReady())
	{
		return false;
	}

	return !bRecordCompletion || (WorldProgress->IsProgressReady()
		&& EventState != ETerEventHostState::Completed && !WorldProgress->IsCompleted());
}

ETerEventHostState ATerEventHost::GetEventState() const
{
	return EventState;
}

APlayerController* ATerEventHost::ResolvePlayer(AActor* StartingPlayer) const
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

bool ATerEventHost::StartEvent(AActor* StartingPlayer)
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
	Request.TargetActor = this;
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
	GetWorldTimerManager().ClearTimer(AutoStartTimer);
	return true;
}

bool ATerEventHost::OwnsRunningSession(FGuid SessionId) const
{
	return !bEndingPlay && !bStoppingSession && EventState == ETerEventHostState::Running
		&& ActiveSession && ActiveSession->RequestId == SessionId
		&& ActiveSession->State == ETerDialoguePlaybackState::Running;
}

APawn* ATerEventHost::GetSessionPlayerPawn(FGuid SessionId) const
{
	const APlayerController* Player = SessionPlayer.Get();
	return OwnsRunningSession(SessionId) && IsValid(Player) ? Player->GetPawn() : nullptr;
}

APlayerController* ATerEventHost::GetSessionPlayerController(FGuid SessionId) const
{
	return OwnsRunningSession(SessionId) ? SessionPlayer.Get() : nullptr;
}

const TMap<FName, FTerEventRoleBinding>& ATerEventHost::GetRoleBindings() const
{
	return RoleBindings;
}

void ATerEventHost::EnsureCinematicSkipTimeout(float ReturnFadeDuration)
{
	if (RuntimePolicy)
	{
		// A skipped cinematic acknowledges only after the authored return fade and next-frame restoration.
		RuntimePolicy->SkipAcknowledgementTimeoutSeconds = FMath::Max(
			RuntimePolicy->SkipAcknowledgementTimeoutSeconds, ReturnFadeDuration + 2.0f);
	}
}

bool ATerEventHost::ResolveRole(const FTerEventRole& RoleReference, TArray<AActor*>& OutActors, FText& OutError) const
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

void ATerEventHost::StopOwnedSession()
{
	bStoppingSession = true;
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->StopDialoguesForOwner(this);
	}
	if (ActiveSession)
	{
		ActiveSession->OnFinished.RemoveDynamic(this, &ThisClass::HandleSessionFinished);
		ActiveSession = nullptr;
	}
	UnbindSessionPlayer();
	bStoppingSession = false;
}

void ATerEventHost::UnbindSessionPlayer()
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

void ATerEventHost::HandleSessionPlayerDeath(FGameplayTag Tag, int32 Count)
{
	if (Count <= 0 || bEndingPlay || bStoppingSession || EventState != ETerEventHostState::Running)
	{
		return;
	}

	StopOwnedSession();
	EventState = ETerEventHostState::NotStarted;
}

void ATerEventHost::HandleSessionFinished(ETerDialoguePlaybackState State, FText Error)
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
		}
		return;
	}

	EventState = ETerEventHostState::Completed;
	if (bRecordCompletion && !WorldProgress->RecordCompleted())
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s completed but could not record persistent completion."), *GetPathName());
	}
}

void ATerEventHost::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasAuthority() || bEndingPlay || bStoppingSession)
	{
		return;
	}

	StopOwnedSession();
	EventState = ETerEventHostState::NotStarted;
	// Auto start is once per level lifetime. Explicit starts still honor saved completion.
}

void ATerEventHost::HandleProgressResolved(bool bCompleted)
{
	if (!bInitialized || bEndingPlay || bStoppingSession)
	{
		return;
	}

	if (bRecordCompletion && bCompleted)
	{
		StopOwnedSession();
		EventState = ETerEventHostState::Completed;
	}
	else if (EventState == ETerEventHostState::Completed && bRecordCompletion)
	{
		EventState = ETerEventHostState::NotStarted;
	}
	TryAutoStart();
}

void ATerEventHost::TryAutoStart()
{
	if (!bAutoStart || bAutoStartAttempted || bAutoStartStopped || !bInitialized || bEndingPlay || bStoppingSession)
	{
		return;
	}
	if (EventState == ETerEventHostState::Running
		|| (bRecordCompletion && WorldProgress->IsProgressReady() && WorldProgress->IsCompleted()))
	{
		bAutoStartAttempted = true;
		GetWorldTimerManager().ClearTimer(AutoStartTimer);
		return;
	}
	if (Script.IsNull())
	{
		bAutoStartStopped = true;
		GetWorldTimerManager().ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped because Script is empty."), *GetPathName());
		return;
	}
	if ((EventReceiver->HasBegunPlay() && !EventReceiver->IsReceiverReady())
		|| (CinematicReceiver->HasBegunPlay() && !CinematicReceiver->IsReceiverReady()))
	{
		bAutoStartStopped = true;
		GetWorldTimerManager().ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped because Receiver registration failed."), *GetPathName());
		return;
	}
	if (!GetWorldTimerManager().IsTimerActive(AutoStartTimer))
	{
		GetWorldTimerManager().SetTimer(AutoStartTimer, this, &ThisClass::TryAutoStart, 0.1f, true);
	}
	if (bRecordCompletion && !WorldProgress->IsProgressReady())
	{
		return;
	}

	UGameInstance* Instance = GetGameInstance();
	APlayerController* Player = Instance ? Instance->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	if (!ResolvePlayer(Player))
	{
		return;
	}

	if (CanStartEvent() && !StartEvent(Player))
	{
		// A valid player and ready receiver reached Playback, which permanently rejected this request.
		bAutoStartStopped = true;
		GetWorldTimerManager().ClearTimer(AutoStartTimer);
		UE_LOG(LogTer, Warning, TEXT("Event host %s: automatic start stopped after Dialogue request rejection."), *GetPathName());
	}
}
