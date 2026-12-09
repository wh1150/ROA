#include "World/Event/TerEventTransitionReceiverComponent.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/MovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "LoadingScreenManager.h"
#include "Engine/Engine.h"
#include "Player/TerLeaveGameTypes.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerTags.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveMessages.h"
#include "Save/TerSaveTags.h"
#include "TerLogChannels.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "World/Event/TerAreaTransitionPresenter.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Event/TerEventTransitionDefinition.h"
#include "World/Progress/TerGlobalWorldProgressSubsystem.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Rest/TerRestCatalog.h"
#include "World/Rest/TerRestCatalogSubsystem.h"
#include "World/Streaming/TerWorldStreamingSubsystem.h"

UTerEventTransitionReceiverComponent::UTerEventTransitionReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventTransitionReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Host = UTerEventHostComponent::FindHostComponent(GetOwner());
	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!Host || !Messages || !Playback)
	{
		return;
	}
	TransitionListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_TransitionArea, this, &ThisClass::HandleAction);
	WaitListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_WaitTransition, this, &ThisClass::HandleAction);
	MoveListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_MovePlayer, this, &ThisClass::HandleAction);
	OpenLevelListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_OpenLevel, this, &ThisClass::HandleAction);
	SetReturnRestListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_SetReturnRest, this, &ThisClass::HandleAction);
	ReturnToTitleListener = Messages->RegisterListener<FTerDialogueActionRequest>(TerEventTags::Action_ReturnToTitle, this, &ThisClass::HandleAction);
	FGameplayTagContainer Tags;
	Tags.AddTag(TerEventTags::Action_TransitionArea);
	Tags.AddTag(TerEventTags::Action_WaitTransition);
	Tags.AddTag(TerEventTags::Action_MovePlayer);
	Tags.AddTag(TerEventTags::Action_OpenLevel);
	Tags.AddTag(TerEventTags::Action_SetReturnRest);
	Tags.AddTag(TerEventTags::Action_ReturnToTitle);
	bRegistered = Playback->RegisterReadyReceiver(this, GetOwner(), Tags);
	if (!bRegistered)
	{
		TransitionListener.Unregister();
		WaitListener.Unregister();
		MoveListener.Unregister();
		OpenLevelListener.Unregister();
		SetReturnRestListener.Unregister();
		ReturnToTitleListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Area transition Receiver registration failed: %s"), *GetPathName());
		return;
	}
	Host->NotifyReceiverReady();
}

void UTerEventTransitionReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventTransitionReceiverComponent::ShutdownReceiver()
{
	if (bShuttingDown)
	{
		return;
	}
	bShuttingDown = true;
	UWorld* World = GetWorld();
	if (bRegistered && World)
	{
		if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			Playback->StopDialoguesForOwner(Host);
			Playback->UnregisterReceiver(this);
		}
	}
	bRegistered = false;
	TransitionListener.Unregister();
	WaitListener.Unregister();
	MoveListener.Unregister();
	OpenLevelListener.Unregister();
	SetReturnRestListener.Unregister();
	ReturnToTitleListener.Unregister();
	OpenLevelSaveListener.Unregister();
	OpenLevelSaveRequestId.Invalidate();
	if (World)
	{
		World->GetTimerManager().ClearTimer(OpenLevelTimer);
		World->GetTimerManager().ClearTimer(OpenLevelSaveTimeout);
	}
	ClearReturnRest();
	// The world is going away: keep the screen as it is rather than flashing back from black.
	ClearReturnToTitle(false);
	Cleanup(true);
	WaitRequests.Reset();
	LastTransitionResults.Reset();
	Host = nullptr;
}

bool UTerEventTransitionReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

bool UTerEventTransitionReceiverComponent::IsCurrent(FGuid RequestId) const
{
	return bHasRequest && !bShuttingDown && ActiveRequest.RequestId == RequestId;
}

void UTerEventTransitionReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!IsReceiverReady() || !Host || Request.CompletionOwner != this || Request.TargetActor != GetOwner()
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId) || Channel != Request.ActionTag)
	{
		return;
	}
	const FTerDialogueActionRequest Copy = Request;
	if (Copy.ActionTag == TerEventTags::Action_WaitTransition)
	{
		HandleWaitTransition(Copy);
		return;
	}
	if (Copy.ActionTag == TerEventTags::Action_OpenLevel)
	{
		HandleOpenLevel(Copy);
		return;
	}
	if (Copy.ActionTag == TerEventTags::Action_SetReturnRest)
	{
		HandleSetReturnRest(Copy);
		return;
	}
	if (Copy.ActionTag == TerEventTags::Action_ReturnToTitle)
	{
		HandleReturnToTitle(Copy);
		return;
	}
	if (Copy.ActionTag == TerEventTags::Action_TransitionArea && GetWorld()->IsPartitionedWorld()
		&& GetOwner()->GetLevel() != GetWorld()->PersistentLevel)
	{
		const FText Error = FText::FromString(TEXT("World Partition transition hosts must live outside streamed cells/Data Layers."));
		RecordTransitionResult(Copy, false, Error);
		Complete(Copy, false, Error);
		return;
	}
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	ATerPlayerController* Controller = Cast<ATerPlayerController>(Host->GetSessionPlayerController(Copy.SessionId));
	const FTerEventTransitionPayload* TransitionPayload = Copy.Payload.GetPtr<FTerEventTransitionPayload>();
	const bool bDeferStreamingGC = Copy.ActionTag == TerEventTags::Action_TransitionArea
		&& TransitionPayload && !TransitionPayload->MoveTargetRole.Key.IsNone() && !GetWorld()->IsPartitionedWorld();
	if (bHasRequest || !Streaming || !Controller || !IsValid(Controller->GetPawn()) || Controller->HasCinematicOwner()
		|| Controller->IsTransitionInputBlocked() || Copy.PayloadVersion != 1
		|| !Streaming->TryAcquireTransition(this, Copy.RequestId, bDeferStreamingGC))
	{
		const FText Error = FText::FromString(TEXT("Player movement/area transition is unavailable or another transition is active."));
		RecordTransitionResult(Copy, false, Error);
		Complete(Copy, false, Error);
		return;
	}
	ActiveRequest = Copy;
	bHasRequest = true;
	if (Copy.ActionTag == TerEventTags::Action_TransitionArea)
	{
		LastTransitionResults.Remove(Copy.SessionId);
	}
	ActionReceivedAt = FPlatformTime::Seconds();
	StreamingDeadline = 0.0;
	bWaitingForGC = false;
	bRevealDelayElapsed = false;
	bUsesVolumeTransition = false;
	bMoved = false;
	bCommitted = false;
	Player = Controller;
	Pawn = Controller->GetPawn();
	OriginalTransform = Pawn->GetActorTransform();
	Controller->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	Pawn->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	if (Copy.ActionTag == TerEventTags::Action_MovePlayer)
	{
		const FTerEventMovePlayerPayload* Payload = Copy.Payload.GetPtr<FTerEventMovePlayerPayload>();
		FText Error;
		const bool bSuccess = Payload && MovePlayer(Payload->TargetRole, Error);
		if (IsCurrent(Copy.RequestId))
		{
			Finish(bSuccess, Error.IsEmpty() && !bSuccess ? FText::FromString(TEXT("Invalid MovePlayer payload.")) : Error);
		}
		return;
	}
	const FTerEventTransitionPayload* Payload = Copy.Payload.GetPtr<FTerEventTransitionPayload>();
	if (!Payload || Payload->Definition.IsNull())
	{
		Finish(false, FText::FromString(TEXT("TransitionArea requires a transition definition.")));
		return;
	}
	Phase = EPhase::Preparing;
	PendingError = FText();
	StreamingHandle = Streaming->OnRequestFinished.AddUObject(this, &ThisClass::HandleStreamingFinished);
	const FGuid Id = Copy.RequestId;
	GetWorld()->GetTimerManager().SetTimer(PrepareTimer, FTimerDelegate::CreateWeakLambda(this, [this, Id]()
	{
		if (IsCurrent(Id))
		{
			Finish(false, FText::FromString(TEXT("Transition definition/presenter loading timed out.")));
		}
	}), bDeferStreamingGC ? 20.0f : 60.0f, false);
	AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Payload->Definition.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &ThisClass::DefinitionLoaded, Id));
	if (!AssetLoad)
	{
		Finish(false, FText::FromString(TEXT("Could not request transition definition loading.")));
	}
}

void UTerEventTransitionReceiverComponent::HandleOpenLevel(const FTerDialogueActionRequest& Request)
{
	const FTerEventOpenLevelPayload* Payload = Request.Payload.GetPtr<FTerEventOpenLevelPayload>();
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (bOpenLevelStarted || bReturnToTitleStarted)
	{
		// Another lane (e.g. a skipped cinematic) already started the same travel, or a title return is under way.
		Complete(Request, true, FText());
		return;
	}
	if (!Payload || Request.PayloadVersion != 1 || Payload->Map.IsNull())
	{
		Complete(Request, false, FText::FromString(TEXT("OpenLevel requires a map.")));
		return;
	}
	// The next map needs the same Experience the current one was opened with.
	FString Options;
	const AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (GameMode && UGameplayStatics::HasOption(GameMode->OptionsString, TEXT("Experience")))
	{
		Options = TEXT("Experience=") + UGameplayStatics::ParseOption(GameMode->OptionsString, TEXT("Experience"));
	}
	bOpenLevelStarted = true;
	bOpenLevelFadeDone = false;
	PendingOpenLevelMap = Payload->Map;
	PendingOpenLevelOptions = Options;
	const float Duration = Payload->FadeOutDuration;
	APlayerController* Controller = Host->GetSessionPlayerController(Request.SessionId);
	if (Controller && Controller->PlayerCameraManager)
	{
		// Zero duration cuts straight to black until the loading screen takes over.
		Controller->PlayerCameraManager->StartCameraFade(Duration > 0.0f ? 0.0f : 1.0f, 1.0f, Duration, FLinearColor::Black, false, true);
	}

	// Carry the player (skills, items, equipment, ...) over by auto-saving now and queueing that save
	// for the next map's runtime, the same path Continue uses. Register before requesting: rejection can be synchronous.
	// Continue must resume on the destination map, not on the last rest point's map.
	if (UTerGlobalWorldProgressSubsystem* Progress = GetWorld()->GetGameInstance()->GetSubsystem<UTerGlobalWorldProgressSubsystem>();
		!Progress || !Progress->SetCurrentMap(PendingOpenLevelMap.ToSoftObjectPath().GetLongPackageName()))
	{
		UE_LOG(LogTer, Warning, TEXT("OpenLevel: could not record the destination map for Continue."));
	}
	OpenLevelSaveRequestId = FGuid::NewGuid();
	const FGuid SaveRequestId = OpenLevelSaveRequestId;
	OpenLevelSaveListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerSaveTags::Message_SaveCompleted, this, &ThisClass::HandleOpenLevelSaveCompleted);
	UTerSaveGameSubsystem* Save = GetWorld()->GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if ((!Save || !Save->RequestAutoSaveWithId(SaveRequestId)) && OpenLevelSaveRequestId == SaveRequestId)
	{
		UE_LOG(LogTer, Warning, TEXT("OpenLevel: carry-over auto save was not accepted; travelling without player state."));
		FinishOpenLevelSave(false);
	}
	else if (OpenLevelSaveRequestId == SaveRequestId)
	{
		constexpr float SaveTimeoutSeconds = 10.0f;
		Timers.SetTimer(OpenLevelSaveTimeout, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UE_LOG(LogTer, Warning, TEXT("OpenLevel: carry-over auto save timed out; travelling without player state."));
			FinishOpenLevelSave(false);
		}), SaveTimeoutSeconds, false);
	}

	Timers.SetTimer(OpenLevelTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		bOpenLevelFadeDone = true;
		TryOpenLevel();
	}), FMath::Max(Duration, UE_KINDA_SMALL_NUMBER), false);
}

void UTerEventTransitionReceiverComponent::HandleOpenLevelSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	if (!OpenLevelSaveRequestId.IsValid() || Message.RequestId != OpenLevelSaveRequestId)
	{
		return;
	}
	const bool bSaved = Message.Result == ETerSaveOperationResult::Success;
	if (!bSaved)
	{
		UE_LOG(LogTer, Warning, TEXT("OpenLevel: carry-over auto save failed (%s); travelling without player state."), *Message.DiagnosticMessage);
	}
	FinishOpenLevelSave(bSaved);
}

void UTerEventTransitionReceiverComponent::FinishOpenLevelSave(const bool bQueueLoad)
{
	OpenLevelSaveListener.Unregister();
	OpenLevelSaveRequestId.Invalidate();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(OpenLevelSaveTimeout);
		UTerSaveGameSubsystem* Save = World->GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		if (bQueueLoad && Save)
		{
			// A load can only be queued once this map's runtime (owned by the player state) has closed;
			// close it now rather than at world teardown, since nothing may save after the carry-over save.
			const APlayerController* LocalController = UGameplayStatics::GetPlayerController(this, 0);
			if (LocalController && LocalController->PlayerState)
			{
				Save->EndRuntime(LocalController->PlayerState);
			}
		}
		if (bQueueLoad && (!Save || !Save->RequestLoadForNextRuntime(UTerSaveGameSubsystem::GetAutoSaveSlotName())))
		{
			UE_LOG(LogTer, Warning, TEXT("OpenLevel: could not queue the carry-over save for the next map."));
		}
	}
	TryOpenLevel();
}

void UTerEventTransitionReceiverComponent::TryOpenLevel()
{
	if (!bOpenLevelFadeDone || OpenLevelSaveRequestId.IsValid() || bShuttingDown)
	{
		return;
	}
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, PendingOpenLevelMap, true, PendingOpenLevelOptions);
}

void UTerEventTransitionReceiverComponent::HandleSetReturnRest(const FTerDialogueActionRequest& Request)
{
	const FTerEventSetReturnRestPayload* Payload = Request.Payload.GetPtr<FTerEventSetReturnRestPayload>();
	if (!Request.bWaitForCompletion || Request.PayloadVersion != 1 || !Payload || !Payload->RestPoint.IsValid())
	{
		Complete(Request, false, FText::FromString(TEXT("SetReturnRest requires WaitForCompletion and a version 1 payload with RestPoint.")));
		return;
	}
	if (bHasReturnRest)
	{
		Complete(Request, false, FText::FromString(TEXT("SetReturnRest is already waiting for a save.")));
		return;
	}

	// Check everything before changing anything, so a rejection never leaves a partial record.
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UTerGlobalWorldProgressSubsystem* Progress = GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>();
	const UTerRestCatalogSubsystem* Catalog = GameInstance->GetSubsystem<UTerRestCatalogSubsystem>();
	UTerSaveGameSubsystem* Save = GameInstance->GetSubsystem<UTerSaveGameSubsystem>();
	const FTerRestCatalogEntry* Entry = Catalog ? Catalog->FindRestByTag(Payload->RestPoint) : nullptr;
	// Progress keys use the persistent map package even for rests placed in a sublevel (LevelPackage).
	const FString MapPackage = Entry ? Entry->Map.ToSoftObjectPath().GetLongPackageName() : FString();
	if (!Progress || !Progress->IsProgressReady() || !Save)
	{
		Complete(Request, false, FText::FromString(TEXT("SetReturnRest requires ready world progress and the save subsystem.")));
		return;
	}
	if (!Entry || !Entry->RestId.IsValid() || MapPackage.IsEmpty())
	{
		Complete(Request, false, FText::FromString(FString::Printf(
			TEXT("SetReturnRest: no single RestCatalog entry with a map carries %s."), *Payload->RestPoint.ToString())));
		return;
	}

	// The rest must load as activated or placement falls back to PlayerStart. False results only mean "already set".
	FTerWorldProgressKey ActivatedKey;
	ActivatedKey.Kind = TerWorldProgressTags::Kind_RestActivated;
	ActivatedKey.Id = Entry->RestId;
	Progress->RecordCompleted(MapPackage, ActivatedKey);
	Progress->SetLastRest(MapPackage, Entry->RestId);
	Progress->SetCurrentMap(MapPackage);

	// Register before requesting: rejection can be synchronous.
	ReturnRestRequest = Request;
	bHasReturnRest = true;
	ReturnRestSaveRequestId = FGuid::NewGuid();
	const FGuid SaveRequestId = ReturnRestSaveRequestId;
	ReturnRestSaveListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerSaveTags::Message_SaveCompleted, this, &ThisClass::HandleReturnRestSaveCompleted);
	if (!Save->RequestAutoSaveWithId(SaveRequestId))
	{
		if (ReturnRestSaveRequestId == SaveRequestId)
		{
			FinishReturnRest(false, FText::FromString(TEXT("SetReturnRest: the auto save was not accepted.")));
		}
		return;
	}
	if (ReturnRestSaveRequestId != SaveRequestId)
	{
		return;
	}

	constexpr float SaveTimeoutSeconds = 10.0f;
	GetWorld()->GetTimerManager().SetTimer(ReturnRestSaveTimeout, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		FinishReturnRest(false, FText::FromString(TEXT("SetReturnRest: the auto save timed out.")));
	}), SaveTimeoutSeconds, false);
}

void UTerEventTransitionReceiverComponent::HandleReturnRestSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	if (!ReturnRestSaveRequestId.IsValid() || Message.RequestId != ReturnRestSaveRequestId)
	{
		return;
	}

	const bool bSaved = Message.Result == ETerSaveOperationResult::Success;
	if (!bSaved)
	{
		FinishReturnRest(false, FText::FromString(FString::Printf(
			TEXT("SetReturnRest: the auto save failed (%s)."), *Message.DiagnosticMessage)));
		return;
	}

	FinishReturnRest(true, FText());
}

void UTerEventTransitionReceiverComponent::FinishReturnRest(const bool bSuccess, const FText& Error)
{
	if (!bHasReturnRest)
	{
		return;
	}

	// The in-memory return point stays either way, so any later auto save still records it.
	const FTerDialogueActionRequest Copy = ReturnRestRequest;
	ClearReturnRest();
	Complete(Copy, bSuccess, Error);
}

void UTerEventTransitionReceiverComponent::ClearReturnRest()
{
	ReturnRestSaveListener.Unregister();
	ReturnRestSaveRequestId.Invalidate();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReturnRestSaveTimeout);
	}
	ReturnRestRequest = FTerDialogueActionRequest();
	bHasReturnRest = false;
}

void UTerEventTransitionReceiverComponent::HandleReturnToTitle(const FTerDialogueActionRequest& Request)
{
	const FTerEventReturnToTitlePayload* Payload = Request.Payload.GetPtr<FTerEventReturnToTitlePayload>();
	if (Request.PayloadVersion != 1 || !Payload)
	{
		Complete(Request, false, FText::FromString(TEXT("ReturnToTitle requires a version 1 payload.")));
		return;
	}
	if (bReturnToTitleStarted || bOpenLevelStarted)
	{
		// Another lane already started leaving this map.
		Complete(Request, true, FText());
		return;
	}

	const TSoftObjectPtr<UWorld> TitleMap = UTerUIStyleSettings::Get().MainMenuMap;
	ATerPlayerController* Controller = Cast<ATerPlayerController>(Host->GetSessionPlayerController(Request.SessionId));
	if (TitleMap.IsNull() || !IsValid(Controller) || !Controller->IsLocalController())
	{
		Complete(Request, false, FText::FromString(TEXT("ReturnToTitle requires MainMenuMap and a local player.")));
		return;
	}

	bReturnToTitleStarted = true;
	bReturnToTitleFading = true;
	ReturnToTitleRequest = Request;
	ReturnToTitlePlayer = Controller;

	const float Duration = FMath::Max(Payload->FadeOutDuration, 0.0f);
	if (Controller->PlayerCameraManager)
	{
		// Zero duration cuts straight to black; the fade holds until the title map replaces this world.
		Controller->PlayerCameraManager->StartCameraFade(Duration > 0.0f ? 0.0f : 1.0f, 1.0f, Duration, FLinearColor::Black, false, true);
	}
	GetWorld()->GetTimerManager().SetTimer(ReturnToTitleTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		FinishReturnToTitleFade();
	}), FMath::Max(Duration, UE_KINDA_SMALL_NUMBER), false);
}

void UTerEventTransitionReceiverComponent::FinishReturnToTitleFade()
{
	if (!bReturnToTitleFading)
	{
		return;
	}

	const FTerDialogueActionRequest Copy = ReturnToTitleRequest;
	ATerPlayerController* Controller = ReturnToTitlePlayer.Get();
	const TSoftObjectPtr<UWorld> TitleMap = UTerUIStyleSettings::Get().MainMenuMap;
	bReturnToTitleFading = false;

	const bool bAccepted = IsValid(Controller)
		&& Controller->RequestLeaveGame(ETerLeaveGameAction::ReturnToTitle, false, this, nullptr, TitleMap);
	if (!bAccepted)
	{
		ClearReturnToTitle(true);
		Complete(Copy, false, FText::FromString(TEXT("ReturnToTitle: the leave request was rejected; staying on this map.")));
		return;
	}

	// Travel is pending: keep bReturnToTitleStarted so nothing else starts another level change.
	// The controller can still drop the leave (context lost); then the held fade must not trap the player.
	ReturnToTitleLeaveListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerPlayerTags::Message_LeaveGame_StateChanged, this, &ThisClass::HandleReturnToTitleLeaveState);
	ReturnToTitleRequest = FTerDialogueActionRequest();
	Complete(Copy, true, FText());
}

void UTerEventTransitionReceiverComponent::HandleReturnToTitleLeaveState(FGameplayTag Channel, const FTerLeaveGameStateMessage& Message)
{
	if (Message.RequestOwner != this || Message.State != ETerLeaveGameState::Idle || !bReturnToTitleStarted)
	{
		return;
	}

	ReturnToTitleLeaveListener.Unregister();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	ReturnToTitleTimer = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(GetWorld()) : nullptr;
		if (Context && !Context->TravelURL.IsEmpty())
		{
			// OpenLevel scheduled the title map; keep the black screen until the world is replaced.
			return;
		}
		UE_LOG(LogTer, Warning, TEXT("ReturnToTitle: the accepted leave was cancelled; restoring the view on %s."), *GetPathName());
		ClearReturnToTitle(true);
	}));
}

void UTerEventTransitionReceiverComponent::ClearReturnToTitle(const bool bRestoreView)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReturnToTitleTimer);
	}
	ReturnToTitleLeaveListener.Unregister();

	ATerPlayerController* Controller = ReturnToTitlePlayer.Get();
	if (bRestoreView && IsValid(Controller) && Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager->StopCameraFade();
	}

	ReturnToTitleRequest = FTerDialogueActionRequest();
	ReturnToTitlePlayer.Reset();
	bReturnToTitleFading = false;
	bReturnToTitleStarted = false;
}

void UTerEventTransitionReceiverComponent::HandleWaitTransition(const FTerDialogueActionRequest& Request)
{
	const FTerEventWaitTransitionPayload* Payload = Request.Payload.GetPtr<FTerEventWaitTransitionPayload>();
	if (!Request.bWaitForCompletion || Request.PayloadVersion != 1 || !Payload
		|| (Payload->Phase != ETerEventTransitionWaitPhase::RevealStarted
			&& Payload->Phase != ETerEventTransitionWaitPhase::Finished))
	{
		Complete(Request, false, FText::FromString(TEXT("WaitTransition requires WaitForCompletion and a valid version 1 phase payload.")));
		return;
	}

	if (bHasRequest && ActiveRequest.ActionTag == TerEventTags::Action_TransitionArea
		&& ActiveRequest.SessionId == Request.SessionId)
	{
		if (!PendingError.IsEmpty())
		{
			Complete(Request, false, PendingError);
		}
		else if (Phase == EPhase::Reveal && Payload->Phase == ETerEventTransitionWaitPhase::RevealStarted)
		{
			Complete(Request, true, FText());
		}
		else
		{
			WaitRequests.Add(Request);
		}
		return;
	}

	if (const FTransitionResult* Result = LastTransitionResults.Find(Request.SessionId))
	{
		// Complete can synchronously remove the session's cached result.
		const FTransitionResult Copy = *Result;
		Complete(Request, Copy.bSuccess, Copy.Error);
		return;
	}
	Complete(Request, true, FText());
}

TArray<FGuid> UTerEventTransitionReceiverComponent::GetWaitRequestIds(FGuid SessionId, bool bRevealOnly) const
{
	TArray<FGuid> RequestIds;
	for (const FTerDialogueActionRequest& Request : WaitRequests)
	{
		if (Request.SessionId != SessionId)
		{
			continue;
		}
		const FTerEventWaitTransitionPayload& Payload = Request.Payload.Get<FTerEventWaitTransitionPayload>();
		if (!bRevealOnly || Payload.Phase == ETerEventTransitionWaitPhase::RevealStarted)
		{
			RequestIds.Add(Request.RequestId);
		}
	}
	return RequestIds;
}

void UTerEventTransitionReceiverComponent::CompleteWaitRequests(const TArray<FGuid>& RequestIds, bool bSuccess, const FText& Error)
{
	for (const FGuid RequestId : RequestIds)
	{
		const int32 Index = WaitRequests.IndexOfByPredicate([RequestId](const FTerDialogueActionRequest& Request)
		{
			return Request.RequestId == RequestId;
		});
		if (Index == INDEX_NONE || bShuttingDown)
		{
			continue;
		}
		const FTerDialogueActionRequest Copy = WaitRequests[Index];
		WaitRequests.RemoveAt(Index);
		Complete(Copy, bSuccess, Error);
	}
}

void UTerEventTransitionReceiverComponent::RecordTransitionResult(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error)
{
	if (Request.ActionTag == TerEventTags::Action_TransitionArea
		&& !bShuttingDown && Host && Host->OwnsRunningSession(Request.SessionId))
	{
		FTransitionResult& Result = LastTransitionResults.FindOrAdd(Request.SessionId);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
	}
}

void UTerEventTransitionReceiverComponent::DefinitionLoaded(FGuid RequestId)
{
	if (!IsCurrent(RequestId))
	{
		return;
	}
	Definition = ActiveRequest.Payload.Get<FTerEventTransitionPayload>().Definition.Get();
	if (!Definition || !FMath::IsFinite(Definition->PhaseTimeout) || Definition->PhaseTimeout <= 0.0f)
	{
		Finish(false, FText::FromString(TEXT("Transition definition is missing or has invalid phase timeout.")));
		return;
	}
	const FTerEventTransitionPayload& Payload = ActiveRequest.Payload.Get<FTerEventTransitionPayload>();
	bUsesVolumeTransition = Definition->Mode == ETerWorldStreamingMode::Sublevel && !Payload.MoveTargetRole.Key.IsNone();
	if (bUsesVolumeTransition)
	{
		if (!FMath::IsFinite(Definition->StreamingWaitTimeout) || Definition->StreamingWaitTimeout <= 0.0f
			|| !FMath::IsFinite(Definition->GarbageCollectionTimeout) || Definition->GarbageCollectionTimeout <= 0.0f
			|| !FMath::IsFinite(Definition->RevealDelay) || Definition->RevealDelay < 0.0f)
		{
			Finish(false, FText::FromString(TEXT("Transition streaming, reveal delay or GC time budget is invalid.")));
			return;
		}
		// D96 and GC run in parallel. Preserve the authored delay by reserving it before movement.
		const double PreRevealBudget = static_cast<double>(Definition->StreamingWaitTimeout) + Definition->GarbageCollectionTimeout;
		StreamingDeadline = ActionReceivedAt + PreRevealBudget
			- FMath::Max(Definition->RevealDelay, Definition->GarbageCollectionTimeout);
		if (StreamingDeadline <= FPlatformTime::Seconds())
		{
			Finish(false, FText::FromString(TEXT("Transition preparation/reveal delay exhausts the pre-reveal budget before streaming can begin.")));
			return;
		}
		UE_LOG(LogTer, Log, TEXT("Transition wait budgets: streaming=%gs GC=%gs preReveal=%gs; authored Dialogue Action must leave additional reveal/rollback time (default Action minimum 30s)."),
			Definition->StreamingWaitTimeout, Definition->GarbageCollectionTimeout, PreRevealBudget);
	}
	const FGuid Id = ActiveRequest.RequestId;
	const double PreparationDeadline = bUsesVolumeTransition ? StreamingDeadline : ActionReceivedAt + 60.0;
	GetWorld()->GetTimerManager().SetTimer(PrepareTimer, FTimerDelegate::CreateWeakLambda(this, [this, Id]()
	{
		if (IsCurrent(Id) && Phase == EPhase::Preparing)
		{
			Finish(false, FText::FromString(TEXT("Transition preparation exceeded its streaming time budget.")));
		}
		else if (IsCurrent(Id) && Phase == EPhase::Cover)
		{
			GetWorld()->GetTimerManager().ClearTimer(PhaseTimer);
			PhaseId.Invalidate();
			BeginRollback(FText::FromString(TEXT("Transition cover exhausted its streaming time budget.")));
		}
	}), static_cast<float>(FMath::Max(0.01, PreparationDeadline - FPlatformTime::Seconds())), false);
	FText Error;
	if (!GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->ValidateTransitionHost(this, Definition, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Area transition rejected: %s"), *Error.ToString());
		Finish(false, Error);
		return;
	}
	if (Definition->PresenterClass.IsNull())
	{
		UE_LOG(LogTer, Warning, TEXT("TransitionArea %s has no presenter; proceeding without cover."), *GetPathName());
		PresenterLoaded(RequestId);
		return;
	}
	AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Definition->PresenterClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &ThisClass::PresenterLoaded, RequestId));
	if (!AssetLoad)
	{
		Finish(false, FText::FromString(TEXT("Could not request presenter class loading.")));
	}
}

void UTerEventTransitionReceiverComponent::PresenterLoaded(FGuid RequestId)
{
	if (!IsCurrent(RequestId))
	{
		return;
	}
	if (!bUsesVolumeTransition)
	{
		GetWorld()->GetTimerManager().ClearTimer(PrepareTimer);
	}
	if (!Player.IsValid() || !Pawn.IsValid())
	{
		Finish(false, FText::FromString(TEXT("Transition player left the world.")));
		return;
	}
	if (GetWorld()->IsPaused())
	{
		Finish(false, FText::FromString(TEXT("Area transition cannot begin cover while the world is paused.")));
		return;
	}
	OriginalTransform = Pawn->GetActorTransform();
	if (!Definition->PresenterClass.IsNull())
	{
		UClass* Class = Definition->PresenterClass.Get();
		if (!Class)
		{
			Finish(false, FText::FromString(TEXT("Presenter class failed to load.")));
			return;
		}
		FActorSpawnParameters Parameters;
		Parameters.OverrideLevel = GetWorld()->PersistentLevel;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.ObjectFlags |= RF_Transient;
		ATerAreaTransitionPresenter* Spawned = GetWorld()->SpawnActor<ATerAreaTransitionPresenter>(Class, OriginalTransform, Parameters);
		if (!IsCurrent(RequestId))
		{
			if (IsValid(Spawned))
			{
				Spawned->Abort(RequestId);
				Spawned->Destroy();
			}
			return;
		}
		if (!IsValid(Spawned))
		{
			Finish(false, FText::FromString(TEXT("Presenter spawning failed.")));
			return;
		}
		Presenter = Spawned;
		Presenter->OnPhaseReported.AddUObject(this, &ThisClass::HandlePhaseReported);
		Presenter->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandlePresenterDestroyed);
	}
	if (IsCurrent(RequestId))
	{
		BeginPhase(false);
	}
}

void UTerEventTransitionReceiverComponent::BeginPhase(bool bReveal)
{
	const FGuid Id = ActiveRequest.RequestId;
	const FGuid SessionId = ActiveRequest.SessionId;
	const FText RevealError = PendingError;
	const TArray<FGuid> WaitIds = bReveal ? GetWaitRequestIds(SessionId, RevealError.IsEmpty()) : TArray<FGuid>();
	Phase = bReveal ? EPhase::Reveal : EPhase::Cover;
	PhaseId = FGuid::NewGuid();
	GetWorld()->GetTimerManager().SetTimer(PhaseTimer, this, &ThisClass::HandlePhaseTimeout, Definition->PhaseTimeout);
	if (!IsValid(Presenter))
	{
		HandlePhaseReported(Id, PhaseId);
		return;
	}
	if (bReveal)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerTransition_StartReveal);
		UE_LOG(LogTer, Log, TEXT("Transition StartReveal: request=%s rollback=%d"), *Id.ToString(), !PendingError.IsEmpty());
		Presenter->StartReveal(Id, PhaseId);
	}
	else
	{
		Presenter->StartCover(Id, PhaseId);
	}
	if (bReveal && IsCurrent(Id))
	{
		// StartReveal may report synchronously, cancel the session, or enqueue another wait.
		CompleteWaitRequests(WaitIds, RevealError.IsEmpty(), RevealError);
	}
}

void UTerEventTransitionReceiverComponent::HandleRevealDelayFinished()
{
	if (IsCurrent(ActiveRequest.RequestId) && Phase == EPhase::WaitingToReveal)
	{
		bRevealDelayElapsed = true;
		PollRevealReadiness();
	}
}

void UTerEventTransitionReceiverComponent::PollRevealReadiness()
{
	if (!bHasRequest || Phase != EPhase::WaitingToReveal)
	{
		return;
	}
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	if (bWaitingForGC)
	{
		FText Error;
		if (Streaming->GetRequestStatus(StreamingRequestId, Error) != ETerWorldStreamingStatus::Completed)
		{
			Finish(false, FText::FromString(TEXT("Committed transition request was interrupted while waiting to reveal.")), true);
			return;
		}
		if (!Streaming->IsTransitionGarbageCollectionReady(StreamingRequestId))
		{
			return;
		}
	}
	if (bRevealDelayElapsed)
	{
		GetWorld()->GetTimerManager().ClearTimer(GCWaitTimer);
		BeginPhase(true);
	}
}

void UTerEventTransitionReceiverComponent::HandlePhaseReported(FGuid RequestId, FGuid ReportedPhaseId)
{
	if (!IsCurrent(RequestId) || ReportedPhaseId != PhaseId || (Phase != EPhase::Cover && Phase != EPhase::Reveal))
	{
		UE_LOG(LogTer, Verbose, TEXT("Ignored stale or out-of-phase area transition report %s/%s."), *RequestId.ToString(), *ReportedPhaseId.ToString());
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(PhaseTimer);
	PhaseId.Invalidate();
	if (Phase == EPhase::Cover)
	{
		BeginActivation();
	}
	else
	{
		Finish(PendingError.IsEmpty(), PendingError);
	}
}

void UTerEventTransitionReceiverComponent::HandlePhaseTimeout()
{
	if (bHasRequest && (Phase == EPhase::Cover || Phase == EPhase::Reveal))
	{
		UE_LOG(LogTer, Warning, TEXT("Area transition presenter did not report before timeout; advancing."));
		HandlePhaseReported(ActiveRequest.RequestId, PhaseId);
	}
}

void UTerEventTransitionReceiverComponent::BeginActivation()
{
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	const FTerEventRole Role = ActiveRequest.Payload.Get<FTerEventTransitionPayload>().MoveTargetRole;
	if (!Role.Key.IsNone() && Definition->Mode == ETerWorldStreamingMode::Sublevel)
	{
		FVector ViewLocation;
		FText Error;
		if (!GetDestinationViewLocation(Role, ViewLocation, Error)
			|| !Streaming->SetTransitionDestination(this, Player.Get(), ViewLocation, Error))
		{
			BeginRollback(Error);
			return;
		}
	}
	Phase = EPhase::Loading;
	PreloadRequestId = Streaming->RequestPreload(this, ActiveRequest.SessionId, Definition);
	StreamingRequestId = PreloadRequestId;
	if (bUsesVolumeTransition)
	{
		Streaming->LimitRequestDeadline(StreamingRequestId, StreamingDeadline);
	}
}

void UTerEventTransitionReceiverComponent::HandleStreamingFinished(FGuid RequestId, ETerWorldStreamingStatus Status)
{
	if (!bHasRequest || RequestId != StreamingRequestId)
	{
		return;
	}
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	if (Status == ETerWorldStreamingStatus::Failed)
	{
		FText Error;
		Streaming->GetRequestStatus(RequestId, Error);
		BeginRollback(Error);
		return;
	}
	if (Status == ETerWorldStreamingStatus::Ready && Phase == EPhase::Loading)
	{
		Phase = EPhase::Activating;
		StreamingRequestId = Streaming->RequestActivation(this, ActiveRequest.SessionId, Definition);
		if (bUsesVolumeTransition)
		{
			Streaming->LimitRequestDeadline(StreamingRequestId, StreamingDeadline);
		}
		return;
	}
	if (Status == ETerWorldStreamingStatus::Ready && Phase == EPhase::Activating)
	{
		if (bUsesVolumeTransition && FPlatformTime::Seconds() >= StreamingDeadline)
		{
			BeginRollback(FText::FromString(TEXT("Transition streaming budget expired before player movement.")));
			return;
		}
		const FGuid Id = ActiveRequest.RequestId;
		const FTerEventRole Role = ActiveRequest.Payload.Get<FTerEventTransitionPayload>().MoveTargetRole;
		FText Error;
		if (!Role.Key.IsNone())
		{
			// Lock-on release can change the camera request. Refresh after that change, before moving.
			if (Pawn.IsValid())
			{
				if (UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>())
				{
					LockOn->EndLockOn();
				}
			}
			if (!IsCurrent(Id))
			{
				return;
			}
			if (Definition->Mode == ETerWorldStreamingMode::Sublevel)
			{
				FVector ViewLocation;
				if (!GetDestinationViewLocation(Role, ViewLocation, Error)
					|| !Streaming->RefreshTransitionVolumes(RequestId, ViewLocation, Error))
				{
					if (!Error.IsEmpty())
					{
						BeginRollback(Error);
					}
					return;
				}
			}
		}
		if (!Role.Key.IsNone() && !MovePlayer(Role, Error))
		{
			if (IsCurrent(Id))
			{
				BeginRollback(Error);
			}
			return;
		}
		if (!IsCurrent(Id))
		{
			return;
		}
		Phase = EPhase::Swapping;
		if (!Streaming->CommitTransition(RequestId))
		{
			BeginRollback(FText::FromString(TEXT("Could not commit area transition.")));
		}
	}
	else if (Status == ETerWorldStreamingStatus::Completed && Phase == EPhase::Swapping)
	{
		bCommitted = true;
		Phase = EPhase::WaitingToReveal;
		bRevealDelayElapsed = false;
		if (bUsesVolumeTransition)
		{
			const double GCDeadline = FMath::Min(
				FPlatformTime::Seconds() + Definition->GarbageCollectionTimeout,
				ActionReceivedAt + Definition->StreamingWaitTimeout + Definition->GarbageCollectionTimeout);
			bWaitingForGC = Streaming->RequestTransitionGarbageCollection(RequestId, GCDeadline);
			if (bWaitingForGC)
			{
				GetWorld()->GetTimerManager().SetTimer(GCWaitTimer, this, &ThisClass::PollRevealReadiness, 0.05f, true);
			}
		}
		if (Definition->RevealDelay > 0.0f)
		{
			GetWorld()->GetTimerManager().SetTimer(
				RevealDelayTimer, this, &ThisClass::HandleRevealDelayFinished, Definition->RevealDelay);
		}
		else
		{
			HandleRevealDelayFinished();
		}
	}
}

bool UTerEventTransitionReceiverComponent::ResolveMoveTarget(const FTerEventRole& Role, FTransform& Target, FText& Error) const
{
	TArray<AActor*> Targets;
	if (!Host || !Player.IsValid() || !Pawn.IsValid() || Player->GetPawn() != Pawn.Get()
		|| !Host->ResolveRole(Role, Targets, Error) || Targets.Num() != 1 || !Targets[0]->HasActorBegunPlay())
	{
		Error = FText::FromString(TEXT("MovePlayer requires one available destination role and the original player pawn."));
		return false;
	}
	const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>();
	FVector TargetLocation = Targets[0]->GetActorLocation();
	TargetLocation.Z += Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.0;
	Target = FTransform(Targets[0]->GetActorRotation(), TargetLocation, Pawn->GetActorScale3D());
	if (Target.ContainsNaN())
	{
		Error = FText::FromString(TEXT("MovePlayer destination transform is invalid."));
		return false;
	}
	return true;
}

bool UTerEventTransitionReceiverComponent::GetDestinationViewLocation(const FTerEventRole& Role, FVector& Location, FText& Error) const
{
	FTransform Target;
	if (!ResolveMoveTarget(Role, Target, Error))
	{
		return false;
	}
	FRotator Rotation;
	Player->GetPlayerViewPoint(Location, Rotation);
	Location += Target.GetLocation() - OriginalTransform.GetLocation();
	if (Location.ContainsNaN())
	{
		Error = FText::FromString(TEXT("Projected destination camera position is invalid."));
		return false;
	}
	return true;
}

bool UTerEventTransitionReceiverComponent::MovePlayer(const FTerEventRole& Role, FText& Error)
{
	FTransform Target;
	if (!ResolveMoveTarget(Role, Target, Error))
	{
		return false;
	}
	const FGuid Id = ActiveRequest.RequestId;
	if (ActiveRequest.ActionTag == TerEventTags::Action_TransitionArea)
	{
		PresenterTranslation = Target.GetLocation() - OriginalTransform.GetLocation();
		// Area transitions preserve the current world-facing direction, velocity and camera view.
		PlayerSpatialTransition = FTransform(FQuat::Identity, PresenterTranslation);
		const bool bSuccess = ApplyPlayerSpatialTransition(PlayerSpatialTransition, PresenterTranslation, Error);
		if (IsCurrent(Id))
		{
			bMoved = bSuccess;
		}
		return bSuccess;
	}
	const FVector Delta = Target.GetLocation() - Pawn->GetActorLocation();
	if (UMovementComponent* Movement = Pawn->FindComponentByClass<UMovementComponent>())
	{
		Movement->StopMovementImmediately();
	}
	bMoved = true;
	if (!Pawn->SetActorTransform(Target, false, nullptr, ETeleportType::TeleportPhysics))
	{
		Error = FText::FromString(TEXT("MovePlayer teleport failed."));
		return false;
	}
	if (!IsCurrent(Id) || !Player.IsValid() || !Pawn.IsValid())
	{
		return false;
	}
	Player->SetControlRotation(FRotator(Player->GetControlRotation().Pitch, Target.Rotator().Yaw, 0.0));
	if (UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Pawn.Get()))
	{
		Camera->ResetAfterTeleport();
	}
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	if (IsValid(Presenter))
	{
		Presenter->AddActorWorldOffset(Delta, false, nullptr, ETeleportType::TeleportPhysics);
	}
	return true;
}

bool UTerEventTransitionReceiverComponent::ApplyPlayerSpatialTransition(
	const FTransform& Transform, const FVector& PresenterOffset, FText& Error)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerTransition_ApplySpatialTransition);
	const FGuid Id = ActiveRequest.RequestId;
	APawn* MovingPawn = Pawn.Get();
	ATerPlayerController* Controller = Player.Get();
	if (!MovingPawn || !Controller || Controller->GetPawn() != MovingPawn)
	{
		Error = FText::FromString(TEXT("Spatial transition requires the original player pawn."));
		return false;
	}

	UMovementComponent* Movement = MovingPawn->GetMovementComponent();
	const FVector Velocity = Movement ? Movement->Velocity : FVector::ZeroVector;
	FRotator ControlRotation = Controller->GetControlRotation();
	ControlRotation.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw + Transform.Rotator().Yaw);
	UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(MovingPawn);
	const FTransform CameraTransform = Camera ? Camera->GetComponentTransform() * Transform : FTransform::Identity;

	TWeakObjectPtr<ATerAreaTransitionPresenter> MovingPresenter = Presenter;
	if (MovingPresenter.IsValid())
	{
		MovingPresenter->ApplySpatialOffset(PresenterOffset);
		if (!IsCurrent(Id) || Pawn.Get() != MovingPawn || Player.Get() != Controller
			|| Controller->GetPawn() != MovingPawn)
		{
			return false;
		}
	}

	// Teleport can synchronously invoke cancellation through overlap/EndPlay callbacks.
	GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->SetTransitionMovementStarted(this, Id);
	if (!MovingPawn->SetActorTransform(MovingPawn->GetActorTransform() * Transform, false, nullptr, ETeleportType::TeleportPhysics))
	{
		if (IsCurrent(Id) && MovingPresenter.IsValid() && Presenter == MovingPresenter.Get())
		{
			MovingPresenter->ApplySpatialOffset(-PresenterOffset);
		}
		Error = FText::FromString(TEXT("Spatial transition teleport failed."));
		return false;
	}
	if (!IsCurrent(Id) || !Pawn.IsValid() || !Player.IsValid())
	{
		return false;
	}

	if (Movement)
	{
		Movement->Velocity = Transform.TransformVectorNoScale(Velocity);
		Movement->UpdateComponentVelocity();
	}
	if (UTerCharacterMovementComponent* CharacterMovement = Cast<UTerCharacterMovementComponent>(Movement))
	{
		CharacterMovement->ApplySpatialTransition(Transform);
	}
	Controller->SetControlRotation(ControlRotation);
	if (Camera)
	{
		Camera->SetWorldTransform(CameraTransform, false, nullptr, ETeleportType::TeleportPhysics);
		Camera->ApplySpatialTransition(Transform);
	}
	if (APlayerCameraManager* Manager = Controller->PlayerCameraManager)
	{
		FMinimalViewInfo View = Manager->GetCameraCacheView();
		View.Location = Transform.TransformPosition(View.Location);
		View.Rotation = (Transform.GetRotation() * View.Rotation.Quaternion()).Rotator();
		Manager->SetCameraCachePOV(View);
		View = Manager->GetLastFrameCameraCacheView();
		View.Location = Transform.TransformPosition(View.Location);
		View.Rotation = (Transform.GetRotation() * View.Rotation.Quaternion()).Rotator();
		Manager->SetLastFrameCameraCachePOV(View);
		Manager->SetGameCameraCutThisFrame();
	}
	return true;
}

void UTerEventTransitionReceiverComponent::BeginRollback(const FText& Error)
{
	PendingError = Error;
	Phase = EPhase::RollingBack;
	const FGuid Id = ActiveRequest.RequestId;
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	FName SourceReleaseLevel;
	const bool bKeepDestination = bMoved && !bCommitted
		&& Streaming->HasTransitionSourceReleaseStarted(StreamingRequestId, &SourceReleaseLevel);
	PhaseId.Invalidate();
	GetWorld()->GetTimerManager().ClearTimer(PhaseTimer);
	GetWorld()->GetTimerManager().ClearTimer(RevealDelayTimer);
	GetWorld()->GetTimerManager().ClearTimer(GCWaitTimer);
	Streaming->CancelRequest(StreamingRequestId);
	Streaming->CancelRequest(PreloadRequestId);
	PreloadRequestId.Invalidate();
	StreamingRequestId.Invalidate();
	if (bKeepDestination)
	{
		UE_LOG(LogTer, Warning, TEXT("Area transition failed after source release started; keeping destination: request=%s sourceLevel=%s cause=%s"),
			*Id.ToString(), *SourceReleaseLevel.ToString(), *PendingError.ToString());
		// Cancellation ends deferred GC and releases its lease. Resume engine volume evaluation
		// at the actual destination before revealing, without inverse movement or source restore.
		Streaming->ReleaseTransition(this, Id);
		bWaitingForGC = false;
		BeginPhase(true);
		return;
	}
	if (bMoved && !bCommitted)
	{
		FText RestoreError;
		if (!ApplyPlayerSpatialTransition(PlayerSpatialTransition.Inverse(), -PresenterTranslation, RestoreError))
		{
			UE_LOG(LogTer, Warning, TEXT("Area transition inverse movement failed: %s"), *RestoreError.ToString());
			if (IsCurrent(Id))
			{
				if (ULoadingScreenManager* Loading = GetWorld()->GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
				{
					Loading->SetLoadingFailure(TEXT("Could not return the player to the previous space after area transition failure."));
				}
				if (Player.IsValid())
				{
					Player->SetTransitionInputBlocked(true);
				}
				Finish(false, PendingError, true);
			}
			return;
		}
		if (!IsCurrent(Id) || !Pawn.IsValid() || !Player.IsValid())
		{
			return;
		}
		bMoved = false;
	}
	if (!bCommitted)
	{
		Streaming->RestoreTransitionSource(this, Id);
	}
	RollbackDeadline = FPlatformTime::Seconds() + 60.0;
	GetWorld()->GetTimerManager().SetTimer(PhaseTimer, this, &ThisClass::PollRollback, 0.05f, true);
}

void UTerEventTransitionReceiverComponent::PollRollback()
{
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	if (Streaming->IsSettled())
	{
		GetWorld()->GetTimerManager().ClearTimer(PhaseTimer);
		BeginPhase(true);
	}
	else if (FPlatformTime::Seconds() >= RollbackDeadline)
	{
		if (ULoadingScreenManager* Loading = GetWorld()->GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->SetLoadingFailure(TEXT("Could not restore the previous space after area transition failure."));
		}
		if (Player.IsValid())
		{
			Player->SetTransitionInputBlocked(true);
		}
		Finish(false, PendingError);
	}
}

void UTerEventTransitionReceiverComponent::HandlePresenterDestroyed(AActor* Actor)
{
	if (bHasRequest && Actor == Presenter)
	{
		Presenter = nullptr;
		UE_LOG(LogTer, Warning, TEXT("Area transition presenter was destroyed; continuing without recreating it."));
		if (Phase == EPhase::Cover || Phase == EPhase::Reveal)
		{
			HandlePhaseReported(ActiveRequest.RequestId, PhaseId);
		}
	}
}

void UTerEventTransitionReceiverComponent::HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	if (!bHasRequest || (Actor != Pawn.Get() && Actor != Player.Get()))
	{
		return;
	}
	if (Reason == EEndPlayReason::Destroyed || Reason == EEndPlayReason::RemovedFromWorld)
	{
		Finish(false, FText::FromString(TEXT("The area transition player left the world before completion.")), true);
	}
	else
	{
		Cleanup(true);
	}
}

void UTerEventTransitionReceiverComponent::Complete(const FTerDialogueActionRequest& Request, bool bSuccess, const FText& Error)
{
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = bSuccess ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = Error;
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Area transition Receiver: %s"), *Error.ToString());
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Area transition completion no longer tracked: %s"), *Request.RequestId.ToString());
		}
	}
}

void UTerEventTransitionReceiverComponent::Finish(bool bSuccess, FText Error, bool bAbortPresenter)
{
	if (!bHasRequest)
	{
		return;
	}
	const FTerDialogueActionRequest Copy = ActiveRequest;
	const TArray<FGuid> WaitIds = Copy.ActionTag == TerEventTags::Action_TransitionArea
		? GetWaitRequestIds(Copy.SessionId) : TArray<FGuid>();
	RecordTransitionResult(Copy, bSuccess, Error);
	Cleanup(bAbortPresenter, false);
	Complete(Copy, bSuccess, Error);
	CompleteWaitRequests(WaitIds, bSuccess, Error);
}

void UTerEventTransitionReceiverComponent::Cleanup(bool bAbort, bool bDiscardWaits)
{
	const FGuid Id = ActiveRequest.RequestId;
	if (bDiscardWaits && ActiveRequest.ActionTag == TerEventTags::Action_TransitionArea)
	{
		const FGuid SessionId = ActiveRequest.SessionId;
		WaitRequests.RemoveAll([SessionId](const FTerDialogueActionRequest& Request)
		{
			return Request.SessionId == SessionId;
		});
		LastTransitionResults.Remove(SessionId);
	}
	ATerPlayerController* Controller = Player.Get();
	ATerAreaTransitionPresenter* Actor = Presenter;
	bHasRequest = false;
	PhaseId.Invalidate();
	Presenter = nullptr;
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(PhaseTimer);
		World->GetTimerManager().ClearTimer(RevealDelayTimer);
		World->GetTimerManager().ClearTimer(GCWaitTimer);
		World->GetTimerManager().ClearTimer(PrepareTimer);
	}
	if (AssetLoad)
	{
		AssetLoad->CancelHandle();
		AssetLoad.Reset();
	}
	if (UTerWorldStreamingSubsystem* Streaming = World ? World->GetSubsystem<UTerWorldStreamingSubsystem>() : nullptr)
	{
		Streaming->OnRequestFinished.Remove(StreamingHandle);
		Streaming->CancelRequest(StreamingRequestId);
		Streaming->CancelRequest(PreloadRequestId);
		Streaming->ReleaseTransition(this, Id);
	}
	StreamingHandle.Reset();
	StreamingRequestId.Invalidate();
	PreloadRequestId.Invalidate();
	if (IsValid(Actor))
	{
		Actor->OnPhaseReported.RemoveAll(this);
		Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandlePresenterDestroyed);
		if (bAbort)
		{
			Actor->Abort(Id);
		}
		Actor->Destroy();
	}
	if (Pawn.IsValid())
	{
		Pawn->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
	Pawn.Reset();
	Player.Reset();
	Definition = nullptr;
	ActiveRequest = FTerDialogueActionRequest();
	if (IsValid(Controller))
	{
		Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
}

void UTerEventTransitionReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (bHasReturnRest && Request.RequestId == ReturnRestRequest.RequestId && Request.SessionId == ReturnRestRequest.SessionId)
	{
		ClearReturnRest();
	}
	if (bReturnToTitleFading && Request.RequestId == ReturnToTitleRequest.RequestId
		&& Request.SessionId == ReturnToTitleRequest.SessionId)
	{
		ClearReturnToTitle(true);
	}
	WaitRequests.RemoveAll([&Request](const FTerDialogueActionRequest& Wait)
	{
		return Wait.RequestId == Request.RequestId && Wait.SessionId == Request.SessionId;
	});
	if (bHasRequest && Request.RequestId == ActiveRequest.RequestId && Request.SessionId == ActiveRequest.SessionId)
	{
		Cleanup(true);
	}
}

void UTerEventTransitionReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (bHasReturnRest && SessionId == ReturnRestRequest.SessionId)
	{
		ClearReturnRest();
	}
	// A fire-and-forget title return outlives a dialogue that simply ended.
	if (bReturnToTitleFading && SessionId == ReturnToTitleRequest.SessionId
		&& (bCancelled || ReturnToTitleRequest.bWaitForCompletion))
	{
		ClearReturnToTitle(true);
	}
	WaitRequests.RemoveAll([SessionId](const FTerDialogueActionRequest& Request)
	{
		return Request.SessionId == SessionId;
	});
	LastTransitionResults.Remove(SessionId);
	if (bHasRequest && SessionId == ActiveRequest.SessionId && (bCancelled || ActiveRequest.bWaitForCompletion))
	{
		Cleanup(true);
	}
}
