#include "Dialogue/TerDialoguePlaybackSubsystem.h"

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NKMLocalizationSubsystem.h"
#include "TerLogChannels.h"
#include "UI/Dialogue/TerDialogueLetterBoxWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialoguePlaybackSubsystem)

#define LOCTEXT_NAMESPACE "TerDialoguePlayback"

UWorld* UTerDialoguePlaybackSession::GetWorld() const { return GetOuter() ? GetOuter()->GetWorld() : nullptr; }
void UTerDialoguePlaybackSession::HandleCompleted()
{
	if (auto* Manager = Cast<UTerDialoguePlaybackSubsystem>(GetOuter())) { Manager->Finish(this, ETerDialoguePlaybackState::Completed); }
}
void UTerDialoguePlaybackSession::HandleFailed(FText InError)
{
	if (auto* Manager = Cast<UTerDialoguePlaybackSubsystem>(GetOuter())) { Manager->Finish(this, ETerDialoguePlaybackState::Failed, InError); }
}

void UTerDialoguePlaybackSession::ClearPublishedSubtitle()
{
	if (!PublishedSubtitleId.IsValid())
	{
		return;
	}

	FTerDialogueSubtitleMessage Message;
	Message.World = GetWorld();
	Message.Player = Request.Player;
	if (!Message.Player && GetWorld() && GetWorld()->GetGameInstance())
	{
		Message.Player = GetWorld()->GetGameInstance()->GetFirstLocalPlayerController(GetWorld());
	}
	Message.SessionId = RequestId;
	Message.PresentationId = PublishedSubtitleId;
	PublishedSubtitleId.Invalidate();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerDialogueTags::Subtitle_Clear, Message);
	}
}

void UTerDialoguePlaybackSession::HandlePresentationChanged(const FTerDialoguePresentationState& InPresentation)
{
	TStrongObjectPtr<UTerDialoguePlaybackSession> KeepAlive(this);
	const FTerDialoguePresentationState Copy = InPresentation;
	if (Copy.Phase != ETerDialoguePresentationPhase::Line)
	{
		ClearPublishedSubtitle();
		return;
	}
	if (!bSubtitlesEnabled || State != ETerDialoguePlaybackState::Running
		|| Copy.Line.AdvancePolicy != ETerDialogueAdvancePolicy::Timed
		|| PublishedSubtitleId == Copy.PresentationId)
	{
		return;
	}

	UGameInstance* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	APlayerController* Player = Request.Player;
	if (!Player && Instance)
	{
		Player = Instance->GetFirstLocalPlayerController(GetWorld());
	}
	if (!IsValid(Player) || !Player->IsLocalController() || Player->GetWorld() != GetWorld()
		|| !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	ClearPublishedSubtitle();
	if (State != ETerDialoguePlaybackState::Running || !bSubtitlesEnabled || !Presentation
		|| Presentation->GetPresentation().PresentationId != Copy.PresentationId)
	{
		return;
	}

	FTerDialogueSubtitleMessage Message;
	Message.World = GetWorld();
	Message.Player = Player;
	Message.SessionId = RequestId;
	Message.PresentationId = Copy.PresentationId;
	Message.SpeakerDisplayName = Copy.Line.SpeakerDisplayName;
	Message.Text = Copy.Line.Content;
	Message.MinimumDisplaySeconds = Copy.Line.MinimumDisplaySeconds;
	PublishedSubtitleId = Copy.PresentationId;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerDialogueTags::Subtitle_Show, Message);
}

bool UTerDialoguePlaybackSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
void UTerDialoguePlaybackSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bShuttingDown = false;
	RegisterRequestListeners();
}
void UTerDialoguePlaybackSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RegisterRequestListeners();
}
void UTerDialoguePlaybackSubsystem::RegisterRequestListeners()
{
	if (bShuttingDown || PlayListener.IsValid() || !UGameplayMessageSubsystem::HasInstance(this)) { return; }
	auto& Messages = UGameplayMessageSubsystem::Get(this);
	PlayListener = Messages.RegisterListener<FTerDialoguePlayRequest>(TerDialogueTags::Play_Request, this, &ThisClass::ReceivePlay);
	StopListener = Messages.RegisterListener<FTerDialogueStopRequest>(TerDialogueTags::Stop_Request, this, &ThisClass::ReceiveStop);
}
void UTerDialoguePlaybackSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	bShuttingDown = true;
	PlayListener.Unregister(); StopListener.Unregister();
	StopAll(); Receivers.Reset();
	Super::OnWorldEndPlay(InWorld);
}
void UTerDialoguePlaybackSubsystem::Deinitialize()
{
	bShuttingDown = true;
	PlayListener.Unregister(); StopListener.Unregister();
	StopAll(); Receivers.Reset();
	Super::Deinitialize();
}
void UTerDialoguePlaybackSubsystem::ReceivePlay(FGameplayTag, const FTerDialoguePlayRequest& Request)
{
	if (Request.World == GetWorld()) { PlayDialogue(Request); }
}
void UTerDialoguePlaybackSubsystem::ReceiveStop(FGameplayTag, const FTerDialogueStopRequest& Request)
{
	if (Request.World == GetWorld()) { StopDialogue(Request.RequestId); }
}
UTerDialoguePlaybackSession* UTerDialoguePlaybackSubsystem::FindSession(FGuid RequestId) const
{
	const auto* Found = Sessions.Find(RequestId);
	return Found ? Found->Get() : nullptr;
}
UTerDialoguePlaybackSession* UTerDialoguePlaybackSubsystem::PlayDialogue(const FTerDialoguePlayRequest& Request)
{
	if (bShuttingDown || (Request.World && Request.World != GetWorld())
		|| (Request.RequestId.IsValid() && UsedRequestIds.Contains(Request.RequestId))) { return nullptr; }
	auto* Session = NewObject<UTerDialoguePlaybackSession>(this);
	Session->Request = Request;
	Session->Request.World = GetWorld();
	Session->RequestId = Request.RequestId.IsValid() ? Request.RequestId : FGuid::NewGuid();
	Session->Request.RequestId = Session->RequestId;
	Session->Sequence = ++NextSequence;
	UsedRequestIds.Add(Session->RequestId);
	if (!Session->Request.Policy) { Session->Request.Policy = NewObject<UTerDialoguePlaybackPolicy>(Session); }
	Sessions.Add(Session->RequestId, Session);
	Session->PreparationTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &ThisClass::BeginPreparation, Session->RequestId));
	return Session;
}
void UTerDialoguePlaybackSubsystem::BeginPreparation(FGuid RequestId)
{
	auto* Session = FindSession(RequestId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Preparing) { return; }
	const auto& Request = Session->Request;
	const auto* Policy = Request.Policy.Get();
	if (Request.Script.IsNull() || !FMath::IsFinite(Policy->PreparationTimeoutSeconds) || Policy->PreparationTimeoutSeconds <= 0.f
		|| (Request.TargetActor && (!IsValid(Request.TargetActor) || Request.TargetActor->GetWorld() != GetWorld()))
		|| (Request.Player && (!IsValid(Request.Player) || Request.Player->GetWorld() != GetWorld()))
		|| (Request.Owner && !IsValid(Request.Owner)))
	{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("InvalidRequest", "Invalid Dialogue script, timeout, owner or world target.")); return; }
	Session->PreparationDeadline = GetWorld()->GetTimeSeconds() + Policy->PreparationTimeoutSeconds;
	TArray<FSoftObjectPath> Paths;
	if (!Request.Script.IsValid()) { Paths.Add(Request.Script.ToSoftObjectPath()); }
	if (Request.bCreateDefaultProviders && !Request.Context)
	{
		for (const auto& Provider : GetDefault<UTerDialogueSettings>()->Providers)
		{ if (!Provider.ProviderClass.IsNull() && !Provider.ProviderClass.IsValid()) { Paths.AddUnique(Provider.ProviderClass.ToSoftObjectPath()); } }
	}
	if (!Paths.IsEmpty())
	{
		Session->LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
			FStreamableDelegate::CreateUObject(this, &ThisClass::TryStart, RequestId));
		if (!Session->LoadHandle.IsValid())
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("LoadStartFailed", "Could not start Dialogue asset loading.")); return; }
	}
	GetWorld()->GetTimerManager().SetTimer(Session->PreparationTimer,
		FTimerDelegate::CreateUObject(this, &ThisClass::TryStart, RequestId), .05f, true);
	TryStart(RequestId);
}
void UTerDialoguePlaybackSubsystem::TryStart(FGuid RequestId)
{
	auto* Session = FindSession(RequestId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Preparing) { return; }
	TStrongObjectPtr<UTerDialoguePlaybackSession> KeepAlive(Session);
	if (GetWorld()->GetTimeSeconds() >= Session->PreparationDeadline)
	{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("PreparationTimeout", "Dialogue preparation timed out waiting for assets, Localization, TerUI or required receivers.")); return; }
	if (Session->LoadHandle.IsValid() && !Session->LoadHandle->HasLoadCompleted()) { return; }
	auto& Request = Session->Request;
	auto* Policy = Request.Policy.Get();
	Session->LoadedScript = Request.Script.Get();
	if (!Session->LoadedScript)
	{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("LoadFailed", "Could not load the Dialogue script or UI class.")); return; }
	if (Request.Owner && !IsValid(Request.Owner))
	{ Finish(Session, ETerDialoguePlaybackState::Cancelled); return; }
	if ((Request.TargetActor && !IsValid(Request.TargetActor)) || (Request.Player && !IsValid(Request.Player)))
	{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("TargetLost", "Dialogue target or player was destroyed during preparation.")); return; }
	auto* GameInstance = GetWorld()->GetGameInstance();
	if (!GameInstance) { Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("NoGameInstance", "Dialogue playback requires a GameInstance.")); return; }
	if (auto* Localization = GameInstance->GetSubsystem<UNKMLocalizationSubsystem>())
	{
		if (!Localization->HasFinishedLoadingStringTables()) { return; }
		if (!Localization->AreStringTablesReady())
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("LocalizationFailed", "Localization String Tables failed to load.")); return; }
	}
	FText Error;
	if (!Session->LoadedScript->ValidateDialogue(Error)) { Finish(Session, ETerDialoguePlaybackState::Failed, Error); return; }
	// Decide UI requirements only after the asynchronously loaded script's mode is known.
	const bool bShowUI = Policy->bShowUI && Session->LoadedScript->ExecutionMode != ETerDialogueExecutionMode::CinematicOnly;
	if (bShowUI && !Session->bUIValidated)
	{
		if (!Request.Player || !Request.Player->IsLocalController() || !Request.Player->GetLocalPlayer()
			|| Policy->WidgetClass.IsNull() || !Policy->LayerTag.IsValid())
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("InvalidUI", "Dialogue UI requires a local player, widget class and layer tag.")); return; }
		if (Request.Player->GetLocalPlayer() != GameInstance->GetFirstGamePlayer())
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("UnsupportedPlayer", "The current TerUI policy supports only its primary local player.")); return; }
		TArray<TObjectPtr<UTerDialoguePlaybackSession>> Existing; Sessions.GenerateValueArray(Existing);
		for (const auto& Other : Existing)
		{
			if (Other == Session || Other->Sequence > Session->Sequence || !Other->Request.Policy->bShowUI || Other->Request.Player != Request.Player
				|| (Other->LoadedScript && Other->LoadedScript->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly)) { continue; }
			if (!Policy->bReplaceExisting)
			{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("UIBusy", "Another Dialogue session already owns this player's UI.")); return; }
			Finish(Other, ETerDialoguePlaybackState::Cancelled);
			if (FindSession(RequestId) != Session) { return; }
		}
		Session->bUIValidated = true;
	}
	if (!Request.Context)
	{
		Request.Context = NewObject<UTerDialogueContext>(Session);
		Request.Context->SetTargetActor(Request.TargetActor);
		if (Request.bCreateDefaultProviders)
		{
			for (const auto& Provider : GetDefault<UTerDialogueSettings>()->Providers)
			{
				UClass* Class = Provider.ProviderClass.Get();
				if (!Class || Class->HasAnyClassFlags(CLASS_Abstract) || Class->IsChildOf(AActor::StaticClass()) || Class->IsChildOf(UActorComponent::StaticClass())) { continue; }
				if (!Request.Context->RegisterProvider(Provider.ProviderId, NewObject<UObject>(Request.Context, Class)))
				{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("ProviderFailed", "Could not register a default Dialogue context provider.")); return; }
			}
		}
	}
	else if (Request.Context->GetTargetActor() != Request.TargetActor)
	{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("ContextTargetMismatch", "Request target and Dialogue Context target must match.")); return; }
	if (bShowUI && !Policy->WidgetClass.IsValid())
	{
		if (Session->bUILoadRequested)
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("UIClassLoadFailed", "Could not load the Dialogue UI class.")); return; }
		Session->bUILoadRequested = true;
		// Script and constructed providers are GC-retained before releasing their loading handle.
		Session->LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Policy->WidgetClass.ToSoftObjectPath());
		if (!Session->LoadHandle.IsValid())
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("UILoadStartFailed", "Could not start Dialogue UI loading.")); }
		return;
	}
	bool bReceiversReady = true;
	for (const FGameplayTag Action : Policy->RequiredActions)
	{
		TArray<FReadyReceiver> Matching;
		for (const auto& Receiver : Receivers)
		{
			if (Receiver.Receiver.IsValid() && !Receiver.Target.IsStale() && Receiver.Target.Get() == Request.TargetActor
				&& Receiver.Actions.HasTagExact(Action)) { Matching.Add(Receiver); }
		}
		if (Matching.Num() > 1)
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("AmbiguousReceiver", "More than one completion owner is registered for a required action and target.")); return; }
		if (Matching.IsEmpty()) { bReceiversReady = false; continue; }
		if (Policy->ReceiverLoadPolicy == ETerDialogueReceiverLoadPolicy::OnDemand) { continue; }
		const auto Match = Matching[0];
		auto* Prepared = Session->PreparedReceivers.FindByPredicate([&Match](const auto& Item) { return Item.Generation == Match.Generation; });
		if (!Prepared)
		{
			UObject* Receiver = Match.Receiver.Get();
			if (!Receiver->Implements<UTerDialogueActionReceiver>())
			{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("NoPreparationContract", "PreloadBeforePlay requires the Dialogue Action Receiver interface.")); return; }
			// Insert before calling external code; an implementation may acknowledge synchronously.
			Session->PreparedReceivers.Add({Receiver, Match.Generation, ETerDialogueReceiverPreparation::Pending});
			const auto Result = ITerDialogueActionReceiver::Execute_PrepareDialogue(Receiver, RequestId, Session->LoadedScript, Request.Context, Error);
			if (FindSession(RequestId) != Session) { return; }
			Prepared = Session->PreparedReceivers.FindByPredicate([&Match](const auto& Item) { return Item.Generation == Match.Generation; });
			if (!Prepared) { return; }
			if (Result == ETerDialogueReceiverPreparation::Failed)
			{ Finish(Session, ETerDialoguePlaybackState::Failed, Error.IsEmpty() ? LOCTEXT("ReceiverPreparationFailed", "Receiver preparation failed.") : Error); return; }
			if (Result == ETerDialogueReceiverPreparation::Ready) { Prepared->State = Result; }
		}
		if (Prepared->State != ETerDialogueReceiverPreparation::Ready) { bReceiversReady = false; }
	}
	if (!bReceiversReady) { return; }
	if (bShowUI)
	{
		Session->LoadedWidgetClass = Policy->WidgetClass.Get();
		auto* UIManager = GameInstance->GetSubsystem<UTerUIManagerSubsystem>();
		if (!UIManager || !UIManager->IsPolicyInitialized()) { return; }
		Session->UIManager = UIManager;
		Session->Widget = Cast<UTerDialogueLetterBoxWidget>(UIManager->PushWidget(Policy->LayerTag, Policy->WidgetClass.Get()));
		if (!Session->Widget)
		{ Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("PushFailed", "Could not push the Dialogue UI onto its configured layer.")); return; }
	}
	Session->Runner = NewObject<UTerDialogueRunner>(Session);
	Session->Runner->ApplyUIVisibility.BindWeakLambda(this, [this, RequestId](bool bVisible, FText& UIError) { return ApplyUIVisibility(RequestId, bVisible, UIError); });
	Session->Runner->PrepareMessageAction.BindWeakLambda(this, [this, RequestId](FTerDialogueActionRequest& Action, FText& ActionError) { return PrepareAction(RequestId, Action, ActionError); });
	Session->Runner->SkipActions.BindWeakLambda(this, [this, RequestId](UTerDialogueRunner*, bool bExplicit) { return RequestSkip(RequestId, bExplicit); });
	Session->Runner->OnMessageActionSettled.AddWeakLambda(this, [this, RequestId](FGuid ActionId) { ActionSettled(RequestId, ActionId); });
	Session->Runner->OnMessageActionCancelled.AddWeakLambda(this, [this, RequestId](FGuid ActionId)
	{
		auto* Active = FindSession(RequestId); if (!Active) { return; }
		const auto* Found = Active->DispatchedRequests.FindByPredicate([ActionId](const auto& Item) { return Item.RequestId == ActionId; });
		if (!Found) { return; }
		const FTerDialogueActionRequest Action = *Found;
		ActionSettled(RequestId, ActionId);
		if (IsValid(Action.CompletionOwner) && Action.CompletionOwner->Implements<UTerDialogueActionReceiver>())
		{ ITerDialogueActionReceiver::Execute_CancelDialogueAction(Action.CompletionOwner, Action); }
	});
	Session->Runner->OnDialogueCompleted.AddDynamic(Session, &UTerDialoguePlaybackSession::HandleCompleted);
	Session->Runner->OnDialogueFailed.AddDynamic(Session, &UTerDialoguePlaybackSession::HandleFailed);
	Session->Presentation = NewObject<UTerDialoguePresentationController>(Session);
	Session->bSubtitlesEnabled = Policy->bPublishSubtitles
		&& Session->LoadedScript->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly;
	if (Policy->bPublishSubtitles && !Session->bSubtitlesEnabled)
	{
		UE_LOG(LogTer, Warning, TEXT("Dialogue subtitle publishing is ignored for Dialogue mode: %s"),
			*Session->LoadedScript->GetPathName());
	}
	if (Session->bSubtitlesEnabled)
	{
		Session->Presentation->OnPresentationChanged.AddUniqueDynamic(
			Session, &UTerDialoguePlaybackSession::HandlePresentationChanged);
	}
	if (!Session->Presentation->BindRunner(Session->Runner, Policy->PresentationOptions, Error))
	{ Finish(Session, ETerDialoguePlaybackState::Failed, Error); return; }
	if (Session->Widget) { Session->Widget->SetPresentationController(Session->Presentation); }
	GetWorld()->GetTimerManager().ClearTimer(Session->PreparationTimer);
	Session->State = ETerDialoguePlaybackState::Running;
	if (Session->LoadedScript->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly
		&& Policy->bHideHUDDuringSession
		&& (Request.Player ? Request.Player->IsLocalController() : GameInstance->GetFirstGamePlayer() != nullptr))
	{
		if (auto* Messages = GameInstance->GetSubsystem<UGameplayMessageSubsystem>())
		{
			Session->bHUDSuppressionPublished = true;
			const FTerUIGameplayHUDSuppressionMessage Message = {GetWorld(), RequestId, true};
			Messages->BroadcastMessage(TerUIMessageTags::GameplayHUDSuppression, Message);
		}
	}
	if (FindSession(RequestId) != Session) { return; }
	Session->OnStarted.Broadcast();
	if (FindSession(RequestId) != Session) { return; }
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerDialoguePlaybackEvent Event; Event.World = GetWorld(); Event.RequestId = RequestId; Event.State = Session->State;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerDialogueTags::Play_Started, Event);
	}
	if (FindSession(RequestId) != Session) { return; }
	Session->Runner->StartDialogue(Session->LoadedScript, Request.Context);
	// Hold loaded classes through context construction / UI creation, then keep UObject references.
	Session->LoadHandle.Reset();
}
void UTerDialoguePlaybackSubsystem::Finish(UTerDialoguePlaybackSession* Session, ETerDialoguePlaybackState State, FText Error)
{
	if (!Session || FindSession(Session->RequestId) != Session) { return; }
	TStrongObjectPtr<UTerDialoguePlaybackSession> KeepAlive(Session);
	Sessions.Remove(Session->RequestId);
	for (auto It = PendingSkips.CreateIterator(); It; ++It) { if (It.Value().SessionId == Session->RequestId) { It.RemoveCurrent(); } }
	Session->State = State; Session->Error = Error;
	GetWorld()->GetTimerManager().ClearTimer(Session->PreparationTimer);
	if (Session->LoadHandle.IsValid()) { Session->LoadHandle->CancelHandle(); Session->LoadHandle.Reset(); }
	if (Session->Runner)
	{
		Session->Runner->OnDialogueCompleted.RemoveAll(Session);
		Session->Runner->OnDialogueFailed.RemoveAll(Session);
		Session->Runner->PrepareMessageAction.Unbind();
		Session->Runner->SkipActions.Unbind();
		Session->Runner->ApplyUIVisibility.Unbind();
		Session->Runner->OnMessageActionSettled.Clear();
		Session->Runner->OnMessageActionCancelled.Clear();
		if (State == ETerDialoguePlaybackState::Cancelled
			|| (State == ETerDialoguePlaybackState::Failed && Session->Runner->GetState() != ETerDialogueRunnerState::Failed))
		{ Session->Runner->StopDialogue(); }
	}
	TArray<TWeakObjectPtr<UObject>> UsedReceivers;
	for (const auto& Prepared : Session->PreparedReceivers) { UsedReceivers.AddUnique(Prepared.Receiver); }
	for (const auto& Action : Session->DispatchedRequests)
	{
		UObject* Receiver = Action.CompletionOwner.Get();
		UsedReceivers.AddUnique(Receiver);
		if (State != ETerDialoguePlaybackState::Completed && IsValid(Receiver) && Receiver->Implements<UTerDialogueActionReceiver>())
		{ ITerDialogueActionReceiver::Execute_CancelDialogueAction(Receiver, Action); }
	}
	for (const auto& WeakReceiver : UsedReceivers)
	{
		if (UObject* Receiver = WeakReceiver.Get(); Receiver && Receiver->Implements<UTerDialogueActionReceiver>())
		{ ITerDialogueActionReceiver::Execute_ReleaseDialogue(Receiver, Session->RequestId, Session->Runner, State != ETerDialoguePlaybackState::Completed); }
	}
	Session->PreparedReceivers.Reset(); Session->DispatchedRequests.Reset();
	Session->bSubtitlesEnabled = false;
	Session->ClearPublishedSubtitle();
	if (Session->Presentation)
	{
		Session->Presentation->OnPresentationChanged.RemoveDynamic(
			Session, &UTerDialoguePlaybackSession::HandlePresentationChanged);
		Session->Presentation->Detach();
	}
	if (Session->Widget)
	{
		Session->Widget->SetPresentationController(nullptr); Session->Widget->DeactivateWidget();
		if (auto* UIManager = Session->UIManager.Get()) { UIManager->RemoveWidget(Session->Request.Policy->LayerTag, Session->Widget); }
		Session->Widget = nullptr;
	}
	if (Session->bHUDSuppressionPublished)
	{
		if (auto* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(
			GetWorld()->GetGameInstance()))
		{
			const FTerUIGameplayHUDSuppressionMessage Message = {GetWorld(), Session->RequestId, false};
			Messages->BroadcastMessage(TerUIMessageTags::GameplayHUDSuppression, Message);
		}
	}
	Session->OnFinished.Broadcast(State, Error);
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerDialoguePlaybackEvent Event; Event.World = GetWorld(); Event.RequestId = Session->RequestId; Event.State = State; Event.Error = Error;
		const FGameplayTag Tag = State == ETerDialoguePlaybackState::Completed ? TerDialogueTags::Play_Completed
			: State == ETerDialoguePlaybackState::Cancelled ? TerDialogueTags::Play_Cancelled : TerDialogueTags::Play_Failed;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(Tag, Event);
	}
}
void UTerDialoguePlaybackSubsystem::ClearEventLinesForPlayer(APlayerController* Player)
{
	if (!IsInGameThread() || !IsValid(Player) || !Player->IsLocalController())
	{
		return;
	}

	TArray<FGuid> Ids;
	Sessions.GetKeys(Ids);
	for (const FGuid Id : Ids)
	{
		UTerDialoguePlaybackSession* Session = FindSession(Id);
		if (!Session || !Session->bSubtitlesEnabled || !Session->Runner)
		{
			continue;
		}
		TStrongObjectPtr<UTerDialoguePlaybackSession> KeepAlive(Session);
		APlayerController* SessionPlayer = Session->Request.Player;
		if (!SessionPlayer && GetWorld()->GetGameInstance())
		{
			SessionPlayer = GetWorld()->GetGameInstance()->GetFirstLocalPlayerController(GetWorld());
		}
		if (SessionPlayer == Player)
		{
			Session->Runner->ClearTimedLine();
		}
	}
}

bool UTerDialoguePlaybackSubsystem::StopDialogue(FGuid RequestId)
{
	auto* Session = FindSession(RequestId);
	if (!Session) { return false; }
	Finish(Session, ETerDialoguePlaybackState::Cancelled); return true;
}

bool UTerDialoguePlaybackSubsystem::ApplyUIVisibility(FGuid SessionId, bool bVisible, FText& Error)
{
	auto* Session = FindSession(SessionId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Running)
	{ Error = LOCTEXT("UIInactiveSession", "Dialogue UI session is no longer active."); return false; }
	TStrongObjectPtr<UTerDialoguePlaybackSession> KeepAlive(Session);
	if (!Session->Request.Policy->bShowUI || Session->LoadedScript->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly) { return true; }
	if (!bVisible)
	{
		auto* Widget = Session->Widget.Get(); Session->Widget = nullptr;
		if (Widget)
		{
			Widget->SetVisibility(ESlateVisibility::Collapsed);
			Widget->SetPresentationController(nullptr);
			if (auto* Manager = Session->UIManager.Get()) { Manager->RemoveWidgetImmediately(Session->Request.Policy->LayerTag, Widget); }
			Widget->DeactivateWidget();
		}
		return FindSession(SessionId) == Session;
	}
	if (Session->Widget) { return true; }
	auto* Manager = Session->UIManager.Get();
	if (!Manager || !Manager->IsPolicyInitialized() || !IsValid(Session->Request.Player) || !Session->LoadedWidgetClass)
	{ Error = LOCTEXT("UIRestoreNotReady", "Dialogue UI cannot be restored: player, UI policy or loaded widget class is missing."); return false; }
	auto* Widget = Cast<UTerDialogueLetterBoxWidget>(Manager->PushWidget(Session->Request.Policy->LayerTag, Session->LoadedWidgetClass));
	if (FindSession(SessionId) != Session)
	{ if (Widget) { Widget->DeactivateWidget(); Manager->RemoveWidget(Session->Request.Policy->LayerTag, Widget); } return false; }
	if (!Widget) { Error = LOCTEXT("UIRestoreFailed", "Could not restore Dialogue UI onto its layer."); return false; }
	Session->Widget = Widget;
	Widget->SetPresentationController(Session->Presentation);
	return FindSession(SessionId) == Session;
}
void UTerDialoguePlaybackSubsystem::StopDialoguesForOwner(UObject* Owner)
{
	if (!Owner) { return; }
	TArray<TObjectPtr<UTerDialoguePlaybackSession>> Existing; Sessions.GenerateValueArray(Existing);
	for (const auto& Session : Existing) { if (Session->Request.Owner == Owner) { StopDialogue(Session->RequestId); } }
}
void UTerDialoguePlaybackSubsystem::StopAll()
{
	TArray<FGuid> Ids; Sessions.GenerateKeyArray(Ids);
	for (const FGuid Id : Ids) { StopDialogue(Id); }
}
bool UTerDialoguePlaybackSubsystem::RegisterReadyReceiver(UObject* Receiver, AActor* TargetActor, const FGameplayTagContainer& Actions)
{
	if (bShuttingDown || !IsValid(Receiver) || Receiver->GetWorld() != GetWorld() || Actions.IsEmpty()
		|| (TargetActor && (!IsValid(TargetActor) || TargetActor->GetWorld() != GetWorld()))) { return false; }
	UnregisterReceiver(Receiver);
	Receivers.Add({Receiver, TargetActor, Actions, ++NextReceiverGeneration}); return true;
}
void UTerDialoguePlaybackSubsystem::UnregisterReceiver(UObject* Receiver)
{
	Receivers.RemoveAll([Receiver](const FReadyReceiver& Item) { return !Item.Receiver.IsValid() || Item.Receiver.Get() == Receiver; });
	TArray<TObjectPtr<UTerDialoguePlaybackSession>> Existing; Sessions.GenerateValueArray(Existing);
	for (const auto& Session : Existing)
	{
		const bool Affected = Session->PreparedReceivers.ContainsByPredicate([Receiver](const auto& Item) { return !Item.Receiver.IsValid() || Item.Receiver.Get() == Receiver; })
			|| Session->DispatchedRequests.ContainsByPredicate([Receiver](const auto& Item) { return !IsValid(Item.CompletionOwner) || Item.CompletionOwner == Receiver; });
		if (Affected) { Finish(Session, ETerDialoguePlaybackState::Failed, LOCTEXT("ReceiverLost", "A Dialogue receiver was unregistered during preparation or an active action.")); }
	}
}

bool UTerDialoguePlaybackSubsystem::CompleteReceiverPreparation(FGuid SessionId, UObject* Receiver, bool bSucceeded, FText Error)
{
	if (!IsInGameThread()) { return false; }
	auto* Session = FindSession(SessionId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Preparing || !IsValid(Receiver)) { return false; }
	auto* Prepared = Session->PreparedReceivers.FindByPredicate([Receiver](const auto& Item) { return Item.Receiver.Get() == Receiver && Item.State == ETerDialogueReceiverPreparation::Pending; });
	if (!Prepared || !Receivers.ContainsByPredicate([Prepared](const auto& Item) { return Item.Generation == Prepared->Generation && Item.Receiver.IsValid(); })) { return false; }
	if (!bSucceeded) { Finish(Session, ETerDialoguePlaybackState::Failed, Error.IsEmpty() ? LOCTEXT("PreparationRejected", "Receiver preparation failed.") : Error); }
	else { Prepared->State = ETerDialogueReceiverPreparation::Ready; }
	return true;
}

bool UTerDialoguePlaybackSubsystem::PrepareAction(FGuid SessionId, FTerDialogueActionRequest& Request, FText& Error)
{
	auto* Session = FindSession(SessionId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Running) { Error = LOCTEXT("InactiveSession", "The Dialogue session is no longer active."); return false; }
	const FReadyReceiver* Match = nullptr;
	for (const auto& Receiver : Receivers)
	{
		if (!Receiver.Receiver.IsValid() || Receiver.Target.IsStale() || Receiver.Target.Get() != Request.TargetActor || !Receiver.Actions.HasTagExact(Request.ActionTag)) { continue; }
		if (Match) { Error = LOCTEXT("AmbiguousAction", "Action dispatch has more than one completion owner."); return false; }
		Match = &Receiver;
	}
	if (!Match) { Error = LOCTEXT("NoActionReceiver", "No ready receiver is registered for this Action Tag and target."); return false; }
	Request.SessionId = SessionId; Request.CompletionOwner = Match->Receiver.Get();
	Request.ReceiverGeneration = Match->Generation;
	Session->DispatchedRequests.Add(Request);
	// Keep the release contract even after a waiting action has successfully completed.
	if (!Session->PreparedReceivers.ContainsByPredicate([Match](const auto& Item) { return Item.Generation == Match->Generation; }))
	{ Session->PreparedReceivers.Add({Match->Receiver, Match->Generation, ETerDialogueReceiverPreparation::Ready}); }
	return true;
}

void UTerDialoguePlaybackSubsystem::ActionSettled(FGuid SessionId, FGuid RequestId)
{
	PendingSkips.Remove(RequestId);
	if (auto* Session = FindSession(SessionId))
	{ Session->DispatchedRequests.RemoveAll([RequestId](const auto& Item) { return Item.RequestId == RequestId; }); }
}

bool UTerDialoguePlaybackSubsystem::CompleteReceiverAction(FGuid SessionId, FGuid RequestId, UObject* Receiver, bool bSucceeded, FText Error)
{
	FTerDialogueActionCompletion Completion; Completion.SessionId = SessionId; Completion.RequestId = RequestId;
	Completion.Status = bSucceeded ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed; Completion.Error = Error;
	return CompleteReceiverActionWithResult(Receiver, Completion);
}

bool UTerDialoguePlaybackSession::RequestSkip(bool bExplicitInput)
{
	auto* Manager = GetWorld() ? GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>() : nullptr;
	return Manager && Manager->RequestSkip(RequestId, bExplicitInput);
}
bool UTerDialoguePlaybackSubsystem::CompleteReceiverActionWithResult(UObject* Receiver, const FTerDialogueActionCompletion& Completion)
{
	if (!IsInGameThread()) { return false; }
	auto* Session = FindSession(Completion.SessionId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Running || !IsValid(Receiver)) { return false; }
	const auto* Found = Session->DispatchedRequests.FindByPredicate([&](const auto& Item) { return Item.RequestId == Completion.RequestId && Item.CompletionOwner == Receiver; });
	if (!Found || !Receivers.ContainsByPredicate([&](const auto& Item) { return Item.Receiver == Receiver && Item.Generation == Found->ReceiverGeneration; })) { return false; }
	const auto Action = *Found; // Receiver/runner callbacks may retire the session and its request array.
	if (Completion.Status == ETerDialogueActionStatus::Cancelled) { return false; }
	if (Completion.Status == ETerDialogueActionStatus::Skipped)
	{
		const auto* Skip = PendingSkips.Find(Completion.RequestId);
		if (!Skip || Skip->SessionId != Completion.SessionId || Skip->SkipId != Completion.SkipRequestId) { return false; }
	}
	FTerDialogueStoredActionResult Result; Result.ActionTag = Action.ActionTag; Result.Status = Completion.Status;
	Result.OutcomeTag = Completion.OutcomeTag; Result.PayloadVersion = Completion.PayloadVersion; Result.Payload = Completion.Payload;
	FText Error;
	if (!TerDialogueActionResults::Validate(Action.ActionTag, Result, Error))
	{ Finish(Session, ETerDialoguePlaybackState::Failed, Error); return false; }
	if (Action.bWaitForCompletion) { return IsValid(Action.Runner) && Action.Runner->CompleteActionWithResult(Completion); }
	// FireAndForget result only retires its operation; never changes a branch or advances the runner.
	ActionSettled(Completion.SessionId, Completion.RequestId); return true;
}
bool UTerDialoguePlaybackSubsystem::RequestSkip(FGuid SessionId, bool bExplicitInput)
{
	if (!IsInGameThread() || !UGameplayMessageSubsystem::HasInstance(this)) { return false; }
	auto* Session = FindSession(SessionId);
	if (!Session || Session->State != ETerDialoguePlaybackState::Running || !Session->Request.Policy) { return false; }
	const double Timeout = Session->Request.Policy->SkipAcknowledgementTimeoutSeconds;
	if (!FMath::IsFinite(Timeout) || Timeout <= 0) { return false; }
	// Freeze the dispatch set. A synchronous skip must not include the next Action it starts.
	const auto Requests = Session->DispatchedRequests;
	bool bAccepted = false;
	for (const auto& Action : Requests)
	{
		Session = FindSession(SessionId);
		if (!Session || !Session->DispatchedRequests.ContainsByPredicate([&](const auto& R) { return R.RequestId == Action.RequestId; })) { continue; }
		if (PendingSkips.Contains(Action.RequestId)) { bAccepted = true; continue; }
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Action.ActionTag);
		if (!Action.bAllowSkip || !Schema || !Schema->bAllowSkip || (!bExplicitInput && Schema->bConsumesAdvanceInput)
			|| (!Action.bWaitForCompletion && !Action.bSkipFireAndForget) || !IsValid(Action.CompletionOwner)
			|| !Action.CompletionOwner->Implements<UTerDialogueActionReceiver>()) { continue; }
		if (!ITerDialogueActionReceiver::Execute_SupportsDialogueActionSkip(Action.CompletionOwner, Action)) { continue; }
		Session = FindSession(SessionId);
		if (!Session || !Session->DispatchedRequests.ContainsByPredicate([&](const auto& R) { return R.RequestId == Action.RequestId; })) { continue; }
		const FGuid SkipId = FGuid::NewGuid();
		PendingSkips.Add(Action.RequestId, {SessionId, SkipId, FPlatformTime::Seconds() + Timeout});
		FTerDialogueActionSkipRequest Message; Message.World = GetWorld(); Message.SessionId = SessionId;
		Message.RequestId = Action.RequestId; Message.SkipRequestId = SkipId; Message.CompletionOwner = Action.CompletionOwner;
		bAccepted = true;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerDialogueTags::Action_Skip_Request, Message);
	}
	return bAccepted;
}
TStatId UTerDialoguePlaybackSubsystem::GetStatId() const
{ RETURN_QUICK_DECLARE_CYCLE_STAT(UTerDialoguePlaybackSubsystem, STATGROUP_Tickables); }
void UTerDialoguePlaybackSubsystem::Tick(float)
{
	TArray<TPair<FGuid, FPendingSkip>> Expired;
	const double Now = FPlatformTime::Seconds();
	for (const auto& Pair : PendingSkips) { if (Now >= Pair.Value.Deadline) { Expired.Emplace(Pair.Key, Pair.Value); } }
	for (const auto& Pair : Expired)
	{
		const auto* Pending = PendingSkips.Find(Pair.Key);
		if (!Pending || Pending->SkipId != Pair.Value.SkipId) { continue; }
		auto* Session = FindSession(Pair.Value.SessionId);
		if (!Session) { PendingSkips.Remove(Pair.Key); continue; }
		const auto* Found = Session->DispatchedRequests.FindByPredicate([&](const auto& R) { return R.RequestId == Pair.Key; });
		if (!Found) { PendingSkips.Remove(Pair.Key); continue; }
		const auto Action = *Found;
		FTerDialogueActionCompletion Completion; Completion.SessionId = Action.SessionId; Completion.RequestId = Action.RequestId;
		Completion.Status = ETerDialogueActionStatus::TimedOut; Completion.Error = FText::FromString(TEXT("Receiver did not acknowledge Dialogue skip."));
		if (Action.bWaitForCompletion) { CompleteReceiverActionWithResult(Action.CompletionOwner, Completion); }
		else { Finish(Session, ETerDialoguePlaybackState::Failed, Completion.Error); }
	}
}

#undef LOCTEXT_NAMESPACE
