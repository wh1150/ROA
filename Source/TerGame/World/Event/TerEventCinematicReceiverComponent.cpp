#include "World/Event/TerEventCinematicReceiverComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PawnMovementComponent.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "World/Event/TerEventCinematicPayload.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "World/Streaming/TerWorldStreamingSubsystem.h"

namespace TerEventCinematicReceiverComponentPrivate
{
	bool ResolveCinematicRole(const UTerEventHostComponent* Host, const FTerEventRole& RoleReference,
		TArray<AActor*>& OutActors, FText& OutError)
	{
		TArray<AActor*> RoleActors;
		OutActors.Reset();
		if (!Host->ResolveRole(RoleReference, RoleActors, OutError))
		{
			return false;
		}

		for (AActor* Actor : RoleActors)
		{
			if (const ATerEnemySpawner* Spawner = Cast<ATerEnemySpawner>(Actor))
			{
				APawn* Enemy = Spawner->GetSpawnedEnemy();
				const ETerEnemySpawnResult Result = Spawner->GetSpawnResult();
				if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed()
					|| Result == ETerEnemySpawnResult::AlreadyDefeated || Result == ETerEnemySpawnResult::Failed)
				{
					OutActors.Reset();
					OutError = FText::FromString(FString::Printf(
						TEXT("Cinematic role '%s': spawner '%s' has no available undefeated enemy."),
						*RoleReference.Key.ToString(), *Spawner->GetPathName()));
					return false;
				}
				Actor = Enemy;
			}
			OutActors.AddUnique(Actor);
		}
		return true;
	}
}

const FName UTerEventCinematicReceiverComponent::PlayerBindingTag(TEXT("Player"));

UTerEventCinematicReceiverComponent::UTerEventCinematicReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEventCinematicReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(Owner) || !Owner->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
		return;
	}

	Host = UTerEventHostComponent::FindHostComponent(Owner);
	if (!IsValid(Host))
	{
		UE_LOG(LogTer, Warning, TEXT("Cinematic Receiver %s: the actor has no event host component."), *GetPathName());
		return;
	}

	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!IsValid(Messages) || !IsValid(Playback))
	{
		return;
	}
	ActionListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_PlayCinematic, this, &ThisClass::HandleAction);
	SkipListener = Messages->RegisterListener<FTerDialogueActionSkipRequest>(
		TerDialogueTags::Action_Skip_Request, this, &ThisClass::HandleSkip);
	FGameplayTagContainer Actions;
	Actions.AddTag(TerEventTags::Action_PlayCinematic);
	bRegistered = Playback->RegisterReadyReceiver(this, Owner, Actions);
	if (!bRegistered)
	{
		ActionListener.Unregister();
		SkipListener.Unregister();
		UE_LOG(LogTer, Warning, TEXT("Cinematic Receiver %s: ready registration failed."), *GetPathName());
		return;
	}

	Host->NotifyReceiverReady();
}

void UTerEventCinematicReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownReceiver();
	Super::EndPlay(EndPlayReason);
}

void UTerEventCinematicReceiverComponent::ShutdownReceiver()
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
			Playback->StopDialoguesForOwner(Host.Get());
			Playback->UnregisterReceiver(this);
		}
	}
	bRegistered = false;
	ActionListener.Unregister();
	SkipListener.Unregister();
	Cleanup();
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>())
	{
		for (FGuid Flow : PreloadFlows)
		{
			Streaming->ReleaseFlow(this, Flow);
		}
	}
	PreloadFlows.Reset();
	Host = nullptr;
}

bool UTerEventCinematicReceiverComponent::IsReceiverReady() const
{
	return bRegistered && !bShuttingDown;
}

void UTerEventCinematicReceiverComponent::HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	const AActor* Owner = GetOwner();
	if (!IsReceiverReady() || !IsValid(Host) || !IsValid(Owner) || !Owner->HasAuthority()
		|| Request.CompletionOwner != this || Request.TargetActor != Owner
		|| !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId) || Channel != Request.ActionTag
		|| (bHasRequest && ActiveRequest.RequestId == Request.RequestId))
	{
		UE_LOG(LogTer, Verbose, TEXT("Cinematic Receiver %s: dropped mismatched or duplicate request."), *GetPathName());
		return;
	}

	// Dispatch data is borrowed. Even rejection uses its own copy across completion reentrancy.
	const FTerDialogueActionRequest RequestCopy = Request;
	const FTerEventCinematicPayload* Payload = RequestCopy.Payload.GetPtr<FTerEventCinematicPayload>();
	if (!Payload || RequestCopy.PayloadVersion != 1 || Payload->Sequence.IsNull()
		|| !FMath::IsFinite(Payload->ReturnFadeDuration) || Payload->ReturnFadeDuration < 0.0f
		|| !FMath::IsFinite(Payload->ReturnFadeDuration + 2.0f) || !RequestCopy.bWaitForCompletion)
	{
		RejectAction(RequestCopy, FText::FromString(TEXT("PlayCinematic requires a v1 payload, sequence, finite non-negative return fade and Wait policy.")));
		return;
	}
	if (bHasRequest || GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->IsTransitionHeld()
		|| GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->IsRestoring()
		|| (!Payload->LoadingTargets.IsNull() && GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->HasRestorationFailed()))
	{
		RejectAction(RequestCopy, FText::FromString(TEXT("A cinematic is already active on this host.")));
		return;
	}
	if (!Payload->OriginRole.Key.IsNone())
	{
		TArray<AActor*> OriginActors;
		FText Error;
		if (!TerEventCinematicReceiverComponentPrivate::ResolveCinematicRole(Host, Payload->OriginRole, OriginActors, Error))
		{
			RejectAction(RequestCopy, Error);
			return;
		}
		if (OriginActors.Num() != 1)
		{
			RejectAction(RequestCopy, FText::FromString(TEXT("Cinematic OriginRole must resolve to exactly one valid actor.")));
			return;
		}
	}

	ATerPlayerController* Player = Cast<ATerPlayerController>(Host->GetSessionPlayerController(RequestCopy.SessionId));
	if (!IsValid(Player) || !IsValid(Player->PlayerCameraManager)
		|| !Player->TryAcquireCinematic(this, RequestCopy.SessionId, RequestCopy.RequestId,
			FTerCanSkipCinematic::CreateUObject(this, &ThisClass::CanSkipActiveCinematic),
			FTerRequestCinematicSkip::CreateUObject(this, &ThisClass::RequestActiveCinematicSkip)))
	{
		RejectAction(RequestCopy, FText::FromString(TEXT("PlayCinematic requires a local TerPlayerController with no other active cinematic.")));
		return;
	}

	ActiveRequest = RequestCopy;
	bHasRequest = true;
	PlayerController = Player;
	CameraManager = Player->PlayerCameraManager;
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	Host->EnsureCinematicSkipTimeout(Payload->ReturnFadeDuration);
	const FGuid RequestId = RequestCopy.RequestId;
	bLoadingReady = Payload->LoadingTargets.IsNull();
	bLoadingFailed = false;
	bSequenceFinished = false;
	LoadingError = FText();
	StartLoadingGate(RequestId);
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}
	SequenceLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Payload->Sequence.ToSoftObjectPath(), FStreamableDelegate::CreateWeakLambda(this, [this, RequestId]()
		{
			PlayLoadedSequence(RequestId);
		}));
	if (!SequenceLoad.IsValid())
	{
		FailActive(FText::FromString(TEXT("Could not request cinematic sequence load.")));
	}
}

void UTerEventCinematicReceiverComponent::PlayLoadedSequence(FGuid RequestId)
{
	if (!bHasRequest || ActiveRequest.RequestId != RequestId || bShuttingDown)
	{
		return;
	}
	ATerPlayerController* Player = PlayerController.Get();
	const FTerEventCinematicPayload Payload = ActiveRequest.Payload.Get<FTerEventCinematicPayload>();
	if (!IsValid(Host) || !Host->OwnsRunningSession(ActiveRequest.SessionId)
		|| !IsValid(Player) || !Player->OwnsCinematic(this, RequestId) || !Payload.Sequence.IsValid())
	{
		FailActive(FText::FromString(TEXT("Cinematic sequence load failed or its owner is unavailable.")));
		return;
	}

	FTransform Origin = FTransform::Identity;
	if (!Payload.OriginRole.Key.IsNone())
	{
		TArray<AActor*> Actors;
		FText Error;
		if (!TerEventCinematicReceiverComponentPrivate::ResolveCinematicRole(Host, Payload.OriginRole, Actors, Error))
		{
			FailActive(Error);
			return;
		}
		if (Actors.Num() != 1)
		{
			FailActive(FText::FromString(TEXT("Cinematic OriginRole became unavailable while loading.")));
			return;
		}
		Origin = FTransform(FRotator(0.0, Actors[0]->GetActorRotation().Yaw, 0.0), Actors[0]->GetActorLocation());
	}

	ALevelSequenceActor* NewActor = nullptr;
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ULevelSequencePlayer* SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(
		this, Payload.Sequence.Get(), Settings, NewActor);
	// Sequence initialization may evaluate authored event tracks and synchronously cancel this request.
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		if (IsValid(NewActor))
		{
			NewActor->Destroy();
		}
		return;
	}
	SequenceActor = NewActor;
	if (!IsValid(SequencePlayer) || !IsValid(SequenceActor))
	{
		FailActive(FText::FromString(TEXT("Could not create cinematic sequence player.")));
		return;
	}
	if (!Payload.OriginRole.Key.IsNone())
	{
		UDefaultLevelSequenceInstanceData* InstanceData = NewObject<UDefaultLevelSequenceInstanceData>(SequenceActor);
		InstanceData->TransformOrigin = Origin;
		SequenceActor->bOverrideInstanceData = true;
		SequenceActor->DefaultInstanceData = InstanceData;
	}
	for (const TPair<FName, FTerEventRoleBinding>& Pair : Host->GetRoleBindings())
	{
		if (Pair.Key == PlayerBindingTag)
		{
			UE_LOG(LogTer, Warning, TEXT("Cinematic Receiver %s: host role '%s' is reserved for the session player and is ignored."),
				*GetPathName(), *Pair.Key.ToString());
			continue;
		}
		if (SequenceActor->FindNamedBindings(Pair.Key).IsEmpty())
		{
			continue;
		}
		TArray<AActor*> Actors;
		FText Error;
		FTerEventRole Reference;
		Reference.Key = Pair.Key;
		if (!TerEventCinematicReceiverComponentPrivate::ResolveCinematicRole(Host, Reference, Actors, Error))
		{
			FailActive(Error);
			return;
		}
		SequenceActor->SetBindingByTag(Pair.Key, Actors);
	}
	if (!SequenceActor->FindNamedBindings(PlayerBindingTag).IsEmpty())
	{
		APawn* Pawn = Player->GetPawn();
		if (!IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
		{
			FailActive(FText::FromString(TEXT("PlayCinematic: the sequence has a 'Player' binding but the session player has no pawn.")));
			return;
		}
		SequenceActor->SetBindingByTag(PlayerBindingTag, {Pawn});
		BoundPlayerPawn = Pawn;
		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
			{
				// Cancel before sampling the tick state restored by the existing hit stop.
				TimeControl->SetCinematicHitStopSuppressed(Pawn, true);
				HitStopSuppressionSubsystem = TimeControl;
			}
			BoundPlayerMovement = Movement;
			Movement->StopMovementImmediately();
			bRestorePlayerMovementTick = Movement->IsComponentTickEnabled();
			if (bRestorePlayerMovementTick)
			{
				Movement->SetComponentTickEnabled(false);
			}
		}
	}
	SequenceActor->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleSequenceActorDestroyed);
	SequencePlayer->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleSequenceFinished);
	bSequencePlaying = true;
	SetHUDSuppressed(true);
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}

	// The player ignores combat hits while the cinematic owns control.
	SetPlayerInvulnerable(true);
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}

	Player->SetCinematicInputActive(this, RequestId, true);
	if (bHasRequest && ActiveRequest.RequestId == RequestId)
	{
		SequencePlayer->Play();
	}
}

void UTerEventCinematicReceiverComponent::StartLoadingGate(FGuid RequestId)
{
	if (bLoadingReady)
	{
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(LoadingTimer, FTimerDelegate::CreateWeakLambda(this, [this, RequestId]()
	{
		if (bHasRequest && ActiveRequest.RequestId == RequestId)
		{
			FailLoadingGate(FText::FromString(TEXT("Cinematic loading definition timed out.")));
		}
	}), 60.0f, false);
	const FSoftObjectPath Path = ActiveRequest.Payload.Get<FTerEventCinematicPayload>().LoadingTargets.ToSoftObjectPath();
	LoadingDefinitionLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateUObject(this, &ThisClass::LoadingDefinitionLoaded, RequestId));
	if (!LoadingDefinitionLoad)
	{
		FailLoadingGate(FText::FromString(TEXT("Could not request cinematic loading definition.")));
	}
}

void UTerEventCinematicReceiverComponent::LoadingDefinitionLoaded(FGuid RequestId)
{
	if (!bHasRequest || ActiveRequest.RequestId != RequestId || bLoadingReady)
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(LoadingTimer);
	UTerWorldStreamingDefinition* Definition = ActiveRequest.Payload.Get<FTerEventCinematicPayload>().LoadingTargets.Get();
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	if (!Definition || !Streaming)
	{
		FailLoadingGate(FText::FromString(TEXT("Cinematic loading definition failed to load.")));
		return;
	}
	LoadingHandle = Streaming->OnRequestFinished.AddUObject(this, &ThisClass::HandleLoadingFinished);
	PreloadId = Streaming->RequestPreload(this, ActiveRequest.SessionId, Definition);
}

void UTerEventCinematicReceiverComponent::HandleLoadingFinished(FGuid RequestId, ETerWorldStreamingStatus Status)
{
	if (!bHasRequest || RequestId != PreloadId || bLoadingReady)
	{
		return;
	}
	if (Status == ETerWorldStreamingStatus::Failed)
	{
		FText Error;
		GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>()->GetRequestStatus(RequestId, Error);
		FailLoadingGate(Error);
	}
	else if (Status == ETerWorldStreamingStatus::Ready)
	{
		bLoadingReady = true;
		const FGuid Id = ActiveRequest.RequestId;
		if (PlayerController.IsValid())
		{
			PlayerController->NotifyCinematicReadinessChanged(this, Id);
		}
		if (bHasRequest && ActiveRequest.RequestId == Id && bSequenceFinished)
		{
			TryFinishAfterSequence();
		}
	}
}

void UTerEventCinematicReceiverComponent::FailLoadingGate(FText Error)
{
	bLoadingFailed = true;
	bLoadingReady = true;
	LoadingError = Error;
	GetWorld()->GetTimerManager().ClearTimer(LoadingTimer);
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>())
	{
		Streaming->CancelRequest(PreloadId);
	}
	PreloadId.Invalidate();
	UE_LOG(LogTer, Warning, TEXT("Cinematic loading gate failed: %s"), *Error.ToString());
	const FGuid Id = ActiveRequest.RequestId;
	if (PlayerController.IsValid())
	{
		PlayerController->NotifyCinematicReadinessChanged(this, Id);
	}
	if (bHasRequest && ActiveRequest.RequestId == Id && bSequenceFinished)
	{
		TryFinishAfterSequence();
	}
}

bool UTerEventCinematicReceiverComponent::IsSkipLoadingReady() const
{
	return bLoadingReady;
}

bool UTerEventCinematicReceiverComponent::CanSkipActiveCinematic() const
{
	if (!bHasRequest || !bSequencePlaying || bReturning || SkipRequestId.IsValid()
		|| !IsSkipLoadingReady() || !ActiveRequest.bAllowSkip)
	{
		return false;
	}
	const FTerDialogueActionSchema* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(ActiveRequest.ActionTag);
	return Schema && Schema->bAllowSkip;
}

bool UTerEventCinematicReceiverComponent::SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest& Request) const
{
	return Request.CompletionOwner == this && Request.SessionId == ActiveRequest.SessionId
		&& Request.RequestId == ActiveRequest.RequestId && CanSkipActiveCinematic();
}

bool UTerEventCinematicReceiverComponent::RequestActiveCinematicSkip()
{
	if (CanSkipActiveCinematic())
	{
		// The managed API fixes the current request set and owns the Skip ACK watchdog.
		return GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->RequestSkip(ActiveRequest.SessionId, true);
	}
	return false;
}

void UTerEventCinematicReceiverComponent::HandleSkip(FGameplayTag Channel, const FTerDialogueActionSkipRequest& Request)
{
	if (!CanSkipActiveCinematic() || Request.World != GetWorld() || Request.CompletionOwner != this
		|| Request.SessionId != ActiveRequest.SessionId || Request.RequestId != ActiveRequest.RequestId
		|| !Request.SkipRequestId.IsValid())
	{
		return;
	}
	const FGuid RequestId = ActiveRequest.RequestId;
	SkipRequestId = Request.SkipRequestId;
	if (IsValid(SequenceActor))
	{
		if (ULevelSequencePlayer* SequencePlayer = SequenceActor->GetSequencePlayer())
		{
			SequencePlayer->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
			// Match UMovieSceneSequencePlayer::GetLastValidTime (protected), in the player's input rate.
			// GetEndTime is exclusive and would release the final camera cut before the return fade.
			const FFrameTime Duration = SequencePlayer->GetDuration().Time;
			FFrameTime LastValidTime = SequencePlayer->GetStartTime().Time;
			if (Duration.GetFrame().Value > 0)
			{
				if (Duration.GetSubFrame() > 0.0f)
				{
					LastValidTime += Duration;
				}
				else
				{
					LastValidTime += FFrameTime(Duration.GetFrame() - 1, 0.99999994f);
				}
			}
			SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(LastValidTime, EUpdatePositionMethod::Jump));
			if (bHasRequest && ActiveRequest.RequestId == RequestId && IsValid(SequencePlayer))
			{
				SequencePlayer->Pause();
			}
		}
	}
	if (bHasRequest && ActiveRequest.RequestId == RequestId)
	{
		TryFinishAfterSequence();
	}
}

void UTerEventCinematicReceiverComponent::HandleSequenceFinished()
{
	TryFinishAfterSequence();
}

void UTerEventCinematicReceiverComponent::TryFinishAfterSequence()
{
	if (!bHasRequest || bReturning)
	{
		return;
	}
	// Record the last evaluated frame before waiting for loading and camera return.
	if (!bSequenceFinished && BoundPlayerPawn.IsValid())
	{
		bHasFinalPawnTransform = true;
		FinalPawnLocation = BoundPlayerPawn->GetActorLocation();
		FinalPawnRotation = BoundPlayerPawn->GetActorRotation();
	}
	bSequenceFinished = true;
	if (!bLoadingReady)
	{
		return;
	}
	bReturning = true;
	// Retain the final evaluation until loading is ready and Sequencer's callback has unwound.
	const FGuid RequestId = ActiveRequest.RequestId;
	ReturnTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, RequestId]()
	{
		if (bHasRequest && ActiveRequest.RequestId == RequestId)
		{
			BeginCameraReturn();
		}
	}));
}

void UTerEventCinematicReceiverComponent::BeginCameraReturn()
{
	const FGuid RequestId = ActiveRequest.RequestId;
	const float Duration = ActiveRequest.Payload.Get<FTerEventCinematicPayload>().ReturnFadeDuration;
	// The player keeps the last evaluated frame; Stop restores every binding to its pre-play state.
	APawn* BoundPawn = bHasFinalPawnTransform ? BoundPlayerPawn.Get() : nullptr;
	const FVector FinalLocation = FinalPawnLocation;
	const FRotator FinalRotation = FinalPawnRotation;
	ClearSequence();
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}
	if (IsValid(BoundPawn) && !BoundPawn->IsActorBeingDestroyed())
	{
		BoundPawn->SetActorLocationAndRotation(FinalLocation, FinalRotation, false, nullptr, ETeleportType::TeleportPhysics);
		if (UPawnMovementComponent* Movement = BoundPawn->GetMovementComponent())
		{
			// Do not carry movement velocity into gameplay after restoring the final transform.
			Movement->StopMovementImmediately();
		}
	}
	bSequencePlaying = false;
	ATerPlayerController* Player = PlayerController.Get();
	if (!IsValid(Player) || !Player->OwnsCinematic(this, RequestId) || !IsValid(Player->GetPawn()))
	{
		FailActive(FText::FromString(TEXT("Cannot restore the cinematic player's gameplay camera.")));
		return;
	}
	Player->SetViewTarget(Player->GetPawn());
	SetHUDSuppressed(false);
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}
	Player->SetCinematicInputActive(this, RequestId, false);
	if (!bHasRequest || ActiveRequest.RequestId != RequestId)
	{
		return;
	}
	// Movement comes back together with input, not after the return fade.
	RestorePlayerMovement();
	// Hits apply again from the moment control returns.
	SetPlayerInvulnerable(false);
	APlayerCameraManager* Camera = CameraManager.Get();
	if (Duration > 0.0f && IsValid(Camera))
	{
		bOwnsFade = true;
		Camera->StartCameraFade(1.0f, 0.0f, Duration, FLinearColor::Black);
		GetWorld()->GetTimerManager().SetTimer(ReturnTimer, this, &ThisClass::FinishReturn, Duration);
		return;
	}
	FinishReturn();
}

void UTerEventCinematicReceiverComponent::RestorePlayerMovement()
{
	if (bRestorePlayerMovementTick && BoundPlayerPawn.IsValid())
	{
		if (UCharacterMovementComponent* Movement = BoundPlayerMovement.Get())
		{
			Movement->SetComponentTickEnabled(true);
		}
	}
	bRestorePlayerMovementTick = false;
	BoundPlayerMovement.Reset();
	if (UTerTimeControlSubsystem* TimeControl = HitStopSuppressionSubsystem.Get())
	{
		TimeControl->SetCinematicHitStopSuppressed(BoundPlayerPawn.Get(), false);
	}
	HitStopSuppressionSubsystem.Reset();
}

void UTerEventCinematicReceiverComponent::SetPlayerInvulnerable(bool bInvulnerable)
{
	if (!bInvulnerable)
	{
		UAbilitySystemComponent* AbilitySystem = InvulnerableAbilitySystem.Get();
		InvulnerableAbilitySystem.Reset();
		if (IsValid(AbilitySystem))
		{
			AbilitySystem->RemoveLooseGameplayTag(TerPlayerTags::State_Invulnerable);
		}
		return;
	}

	if (InvulnerableAbilitySystem.IsValid())
	{
		return;
	}

	const ATerPlayerController* Player = PlayerController.Get();
	APawn* Pawn = IsValid(Player) ? Player->GetPawn() : nullptr;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	if (!IsValid(AbilitySystem))
	{
		UE_LOG(LogTer, Log, TEXT("Cinematic Receiver %s: the session pawn has no ability system; the player stays vulnerable."),
			*GetPathName());
		return;
	}

	// Record the owner first so a reentrant cleanup from tag callbacks removes this count.
	InvulnerableAbilitySystem = AbilitySystem;
	AbilitySystem->AddLooseGameplayTag(TerPlayerTags::State_Invulnerable);
}

void UTerEventCinematicReceiverComponent::FinishReturn()
{
	if (!bHasRequest)
	{
		return;
	}
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = ActiveRequest.SessionId;
	Completion.RequestId = ActiveRequest.RequestId;
	Completion.SkipRequestId = SkipRequestId;
	Completion.Status = ETerDialogueActionStatus::Completed;
	if (bLoadingFailed)
	{
		Completion.Status = ETerDialogueActionStatus::Failed;
	}
	else if (SkipRequestId.IsValid())
	{
		Completion.Status = ETerDialogueActionStatus::Skipped;
	}
	Completion.Error = LoadingError;
	Cleanup(!bLoadingFailed);
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		const bool bAccepted = Playback->CompleteReceiverActionWithResult(this, Completion);
		if (!bAccepted)
		{
			UE_LOG(LogTer, Verbose, TEXT("Cinematic completion was no longer tracked: %s."), *Completion.RequestId.ToString());
		}
	}
}

void UTerEventCinematicReceiverComponent::RejectAction(FTerDialogueActionRequest Request, FText Error)
{
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = ETerDialogueActionStatus::Failed;
	Completion.Error = MoveTemp(Error);
	UE_LOG(LogTer, Warning, TEXT("Cinematic Receiver %s: %s"), *GetPathName(), *Completion.Error.ToString());
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Cinematic failure was no longer tracked: %s."), *Request.RequestId.ToString());
		}
	}
}

void UTerEventCinematicReceiverComponent::FailActive(FText Error)
{
	if (!bHasRequest)
	{
		return;
	}
	const FTerDialogueActionRequest Request = ActiveRequest;
	Cleanup();
	RejectAction(Request, MoveTemp(Error));
}

void UTerEventCinematicReceiverComponent::SetHUDSuppressed(bool bSuppress)
{
	if (bHUDSuppressed == bSuppress)
	{
		return;
	}
	bHUDSuppressed = bSuppress;
	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetWorld()->GetGameInstance()))
	{
		const FTerUIGameplayHUDSuppressionMessage Message = {GetWorld(), ActiveRequest.RequestId, bSuppress};
		Messages->BroadcastMessage(TerUIMessageTags::GameplayHUDSuppression, Message);
	}
}

void UTerEventCinematicReceiverComponent::ClearSequence()
{
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	if (IsValid(Actor))
	{
		Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleSequenceActorDestroyed);
		if (ULevelSequencePlayer* SequencePlayer = Actor->GetSequencePlayer())
		{
			SequencePlayer->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
			SequencePlayer->Stop();
		}
		if (!Actor->IsActorBeingDestroyed())
		{
			Actor->Destroy();
		}
	}
}

void UTerEventCinematicReceiverComponent::Cleanup(bool bKeepPreload)
{
	const FGuid RequestId = ActiveRequest.RequestId;
	ATerPlayerController* Player = PlayerController.Get();
	APlayerCameraManager* Camera = CameraManager.Get();
	const bool bRestoreCamera = bSequencePlaying;
	bHasRequest = false;
	bSequencePlaying = false;
	bReturning = false;
	bSequenceFinished = false;
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>())
	{
		Streaming->OnRequestFinished.Remove(LoadingHandle);
		if (bKeepPreload && PreloadId.IsValid())
		{
			PreloadFlows.Add(ActiveRequest.SessionId);
		}
		else
		{
			Streaming->CancelRequest(PreloadId);
		}
	}
	LoadingHandle.Reset();
	PreloadId.Invalidate();
	if (LoadingDefinitionLoad)
	{
		LoadingDefinitionLoad->CancelHandle();
		LoadingDefinitionLoad.Reset();
	}
	SkipRequestId.Invalidate();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReturnTimer);
		World->GetTimerManager().ClearTimer(LoadingTimer);
	}
	if (SequenceLoad)
	{
		SequenceLoad->CancelHandle();
		SequenceLoad->ReleaseHandle();
		SequenceLoad.Reset();
	}
	ClearSequence();
	if (IsValid(Player) && Player->OwnsCinematic(this, RequestId))
	{
		if (bRestoreCamera && IsValid(Player->GetPawn()))
		{
			Player->SetViewTarget(Player->GetPawn());
		}
		if (bOwnsFade && IsValid(Camera))
		{
			Camera->StopCameraFade();
		}
	}
	bOwnsFade = false;
	RestorePlayerMovement();
	SetPlayerInvulnerable(false);
	SetHUDSuppressed(false);
	ActiveRequest = FTerDialogueActionRequest();
	PlayerController.Reset();
	CameraManager.Reset();
	BoundPlayerPawn.Reset();
	bHasFinalPawnTransform = false;
	if (IsValid(Player))
	{
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
		// All receiver state is cleared before the UI notification can start another Action.
		Player->ReleaseCinematic(this, RequestId);
	}
}

void UTerEventCinematicReceiverComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (bHasRequest && Request.SessionId == ActiveRequest.SessionId && Request.RequestId == ActiveRequest.RequestId)
	{
		Cleanup();
	}
}

void UTerEventCinematicReceiverComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (bHasRequest && SessionId == ActiveRequest.SessionId)
	{
		// This receiver accepts Wait only; normal Release cannot own independent Forget work.
		Cleanup();
	}
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>())
	{
		Streaming->ReleaseFlow(this, SessionId);
	}
	PreloadFlows.Remove(SessionId);
}

void UTerEventCinematicReceiverComponent::HandleSequenceActorDestroyed(AActor* Actor)
{
	if (bHasRequest && Actor == SequenceActor)
	{
		FailActive(FText::FromString(TEXT("The cinematic sequence actor was destroyed before completion.")));
	}
}

void UTerEventCinematicReceiverComponent::HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	if (bHasRequest && Actor == PlayerController.Get())
	{
		if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
		{
			FailActive(FText::FromString(TEXT("The cinematic player left the world before completion.")));
		}
		else
		{
			Cleanup();
		}
	}
}
