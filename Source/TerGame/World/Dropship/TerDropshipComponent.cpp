#include "World/Dropship/TerDropshipComponent.h"

#include "Camera/CameraShakeSourceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "World/Event/TerEventDropshipPayload.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "Evaluation/MovieSceneEvaluationTemplateInstance.h"
#include "Evaluation/MovieSceneSequenceHierarchy.h"
#include "TerLogChannels.h"

UTerDropshipComponent::UTerDropshipComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UTerDropshipComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	Mesh = Owner ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!IsValid(Mesh))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: the owner has no skeletal mesh."), *GetPathName());
		SetComponentTickEnabled(false);
		return;
	}
	InitialPlacementTransform = FTransform(Owner->GetActorQuat(), Owner->GetActorLocation());
	DeliveryShakeSource = Owner->FindComponentByClass<UCameraShakeSourceComponent>();
	// Preload sequences and cargo so the dialogue trigger never stalls on first use.
	TArray<FSoftObjectPath> Paths;
	if (!DeliverySequence.IsNull()) { Paths.Add(DeliverySequence.ToSoftObjectPath()); }
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		if (!Entry.EnemyClass.IsNull()) { Paths.AddUnique(Entry.EnemyClass.ToSoftObjectPath()); }
	}
	SetDropshipHidden(bHiddenUntilDelivery);
	RegisterDialogueRoute();

	bAutoStartPending = bAutoStart && Owner->HasAuthority();
	if (!Paths.IsEmpty())
	{
		FStreamableDelegate OnLoaded;
		if (bAutoStartPending)
		{
			OnLoaded = FStreamableDelegate::CreateUObject(this, &ThisClass::HandleDeliveryAssetsLoaded);
		}
		PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, MoveTemp(OnLoaded));
	}
	if (bAutoStartPending && !PreloadHandle.IsValid())
	{
		HandleDeliveryAssetsLoaded();
	}
}

void UTerDropshipComponent::HandleDeliveryAssetsLoaded()
{
	if (!bAutoStartPending)
	{
		return;
	}
	bAutoStartPending = false;
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		if (Entry.Count > 0 && !Entry.EnemyClass.IsNull() && !Entry.EnemyClass.Get())
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: auto start could not load cargo %s."),
				*GetPathName(), *Entry.EnemyClass.ToString());
			return;
		}
	}
	StartDelivery();
}

void UTerDropshipComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bAutoStartPending = false;
	UnregisterDialogueRoute();
	ClearSequence();
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->CancelHandle();
		PreloadHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool UTerDropshipComponent::StartDelivery()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Mesh) || !IsValid(Owner) || !Owner->HasAuthority()
		|| (State != ETerDropshipState::Idle && State != ETerDropshipState::Finished))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cannot start (mesh=%d, authority=%d, state=%d)."),
			*GetPathName(), IsValid(Mesh), IsValid(Owner) && Owner->HasAuthority(), static_cast<int32>(State));
		return false;
	}
	ULevelSequence* Sequence = DeliverySequence.Get();
	if (!Sequence)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: delivery sequence is not loaded."), *GetPathName());
		return false;
	}
	bAutoStartPending = false;
	PendingCargo.Reset();
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		for (int32 Index = 0; Index < Entry.Count; ++Index)
		{
			if (!Entry.EnemyClass.IsNull())
			{
				PendingCargo.Add(Entry.EnemyClass);
			}
		}
	}
	DroppedEnemies.Reset();
	DropIndex = 0;
	SetState(ETerDropshipState::Arriving);
	SetDropshipHidden(false);
	if (!PlayDeliverySequence(Sequence))
	{
		CancelDelivery();
		return false;
	}
	if (UCameraShakeSourceComponent* ShakeSource = DeliveryShakeSource.Get(); ShakeSource && ShakeSource->CameraShake)
	{
		ShakeSource->Start();
	}
	return true;
}

void UTerDropshipComponent::CancelDelivery()
{
	bAutoStartPending = false;
	if (bCancelling)
	{
		return;
	}
	bCancelling = true;
	const bool bWasRunning = State != ETerDropshipState::Idle && State != ETerDropshipState::Finished;
	ClearSequence();
	PendingCargo.Reset();
	SetState(ETerDropshipState::Idle);
	SetDropshipHidden(bHiddenUntilDelivery);
	if (bWasRunning)
	{
		// Cancelled from gameplay before the cargo dropped: the dialogue waiting on it fails.
		CompleteDialogueAction(false, FText::FromString(TEXT("The dropship delivery was cancelled before its cargo dropped.")));
		OnDeliveryEndedNative.Broadcast(this);
	}
	bCancelling = false;
}

void UTerDropshipComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(Mesh) || DeltaTime <= UE_SMALL_NUMBER)
	{
		return;
	}
	UpdateDelivery(DeltaTime);
}

void UTerDropshipComponent::SetState(ETerDropshipState NewState)
{
	State = NewState;
}

void UTerDropshipComponent::UpdateDelivery(float DeltaTime)
{
	ULevelSequencePlayer* Player = IsValid(SequenceActor) ? SequenceActor->GetSequencePlayer() : nullptr;
	if (!IsValid(Player))
	{
		CancelDelivery();
		return;
	}

	if (State == ETerDropshipState::Arriving && Player->IsPaused() && Player->GetCurrentTime().Time >= DropFrame)
	{
		DropTimer = 0.0f;
		SetState(ETerDropshipState::Dropping);
		Player->PlayTo(FMovieSceneSequencePlaybackParams(DepartFrame, EUpdatePositionMethod::Play), {});
		OnArrived.Broadcast();
		return;
	}

	if (State == ETerDropshipState::Dropping)
	{
		DropTimer -= DeltaTime;
		if (!PendingCargo.IsEmpty() && DropTimer <= 0.0f)
		{
			SpawnNextCargo();
			DropTimer = DropInterval;
		}
		if (State == ETerDropshipState::Dropping && PendingCargo.IsEmpty())
		{
			SetState(ETerDropshipState::AfterDrop);
			CompleteDialogueAction(true, FText());
			OnCargoDropped.Broadcast();
			OnCargoDroppedNative.Broadcast(this);
		}
	}

	if (IsValid(SequenceActor) && SequenceActor->GetSequencePlayer() == Player && Player->IsPaused()
		&& Player->GetCurrentTime().Time >= DepartFrame)
	{
		if (State == ETerDropshipState::Dropping)
		{
			Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(DropFrame, EUpdatePositionMethod::Jump));
			if (IsValid(SequenceActor) && SequenceActor->GetSequencePlayer() == Player && State == ETerDropshipState::Dropping)
			{
				Player->PlayTo(FMovieSceneSequencePlaybackParams(DepartFrame, EUpdatePositionMethod::Play), {});
			}
		}
		else if (State == ETerDropshipState::AfterDrop)
		{
			SetState(ETerDropshipState::Departing);
			Player->Play();
		}
	}
	if (State == ETerDropshipState::Departing && bSequenceFinished)
	{
		FinishDelivery();
	}
}

bool UTerDropshipComponent::PlayDeliverySequence(ULevelSequence* Sequence)
{
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (!MovieScene || !MovieScene->GetPlaybackRange().HasLowerBound() || !MovieScene->GetPlaybackRange().HasUpperBound())
	{
		return false;
	}

	const FMovieSceneMarkedFrame* Arrival = nullptr;
	const FMovieSceneMarkedFrame* Drop = nullptr;
	const FMovieSceneMarkedFrame* Depart = nullptr;
	for (const FMovieSceneMarkedFrame& Mark : MovieScene->GetMarkedFrames())
	{
		const FName Label(*Mark.Label);
		if (Label == ArrivalMarker && !Arrival)
		{
			Arrival = &Mark;
		}
		else if (Label == DropMarker && !Drop)
		{
			Drop = &Mark;
		}
		else if (Label == DepartMarker && !Depart)
		{
			Depart = &Mark;
		}
	}
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	if (!Arrival || !Drop || !Depart || !Range.Contains(Arrival->FrameNumber) || !Range.Contains(Depart->FrameNumber)
		|| Arrival->FrameNumber >= Drop->FrameNumber || Drop->FrameNumber >= Depart->FrameNumber)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: expected ordered Arrival, Drop and Depart markers within the playback range."), *GetPathName());
		return false;
	}

	const FFrameRate TickRate = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const FFrameTime ArrivalFrame = FFrameRate::TransformTime(Arrival->FrameNumber, TickRate, DisplayRate);
	DropFrame = FFrameRate::TransformTime(Drop->FrameNumber, TickRate, DisplayRate);
	DepartFrame = FFrameRate::TransformTime(Depart->FrameNumber, TickRate, DisplayRate);

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ALevelSequenceActor* OutActor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, OutActor);
	if (!IsValid(Player) || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: could not create the delivery sequence player."), *GetPathName());
		if (IsValid(OutActor))
		{
			OutActor->Destroy();
		}
		return false;
	}
	if (bOffsetSequenceFromPlacement)
	{
		if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(OutActor->DefaultInstanceData))
		{
			FTransform Origin = InitialPlacementTransform;
			Origin.SetTranslation(InitialPlacementTransform.TransformPositionNoScale(-SequenceAuthoredLocation));
			InstanceData->TransformOrigin = Origin;
			OutActor->bOverrideInstanceData = true;
		}
	}
	if (!SequenceBindingTag.IsNone())
	{
		for (const FMovieSceneObjectBindingID& Binding : Sequence->FindBindingsByTag(SequenceBindingTag))
		{
			OutActor->SetBinding(Binding, {GetOwner()}, false);
		}
		if (const FMovieSceneSequenceHierarchy* Hierarchy = Player->GetEvaluationTemplate().GetHierarchy())
		{
			for (const auto& [SequenceID, Data] : Hierarchy->AllSubSequenceData())
			{
				if (const UMovieSceneSequence* SubSequence = Data.GetSequence())
				{
					for (const FMovieSceneObjectBindingID& Binding : SubSequence->FindBindingsByTag(SequenceBindingTag))
					{
						const FMovieSceneObjectBindingID RootBinding(UE::MovieScene::FFixedObjectBindingID(Binding.GetGuid(), SequenceID));
						OutActor->SetBinding(RootBinding, {GetOwner()}, false);
					}
				}
			}
		}
	}
	SequenceActor = OutActor;
	bSequenceFinished = false;
	Player->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);
	// --- 재생 전 상태를 잡은 뒤 진입 시작 프레임으로 이동한다.
	Player->Play();
	if (SequenceActor != OutActor || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: delivery player was released during startup."), *GetPathName());
		return false;
	}
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(ArrivalFrame, EUpdatePositionMethod::Jump));
	if (SequenceActor != OutActor || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: delivery player was released at the Arrival marker."), *GetPathName());
		return false;
	}
	Player->PlayTo(FMovieSceneSequencePlaybackParams(DropFrame, EUpdatePositionMethod::Play), {});
	return true;
}

void UTerDropshipComponent::HandleSequenceFinished()
{
	bSequenceFinished = true;
}

void UTerDropshipComponent::ClearSequence()
{
	if (UCameraShakeSourceComponent* ShakeSource = DeliveryShakeSource.Get())
	{
		ShakeSource->StopAllCameraShakes();
	}
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	if (!IsValid(Actor))
	{
		return;
	}
	if (ULevelSequencePlayer* Player = Actor->GetSequencePlayer())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		Player->Stop();
	}
	Actor->Destroy();
}

void UTerDropshipComponent::SpawnNextCargo()
{
	const TSoftClassPtr<APawn> SoftClass = PendingCargo[0];
	PendingCargo.RemoveAt(0);
	UClass* EnemyClass = SoftClass.Get();
	if (!EnemyClass)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo %s was not preloaded; loading synchronously."), *GetPathName(), *SoftClass.ToString());
		EnemyClass = SoftClass.LoadSynchronous();
	}
	if (!EnemyClass)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo class %s is missing."), *GetPathName(), *SoftClass.ToString());
		return;
	}
	// Consecutive enemies use different points at the door; a point is reused only after the earlier enemy has fallen away.
	const int32 Index = DropIndex++;
	FVector Offset;
	if (DropOffsets.Num() > 0)
	{
		Offset = DropOffsets[Index % DropOffsets.Num()];
	}
	else
	{
		// Five lanes across the door: center, both sides, then in between.
		static constexpr double LaneFactors[] = { 0.0, -1.0, 1.0, -0.5, 0.5 };
		Offset = DropOffset + FVector(LaneFactors[Index % UE_ARRAY_COUNT(LaneFactors)] * DropSpacing, 0.0, 0.0);
	}
	Offset += FVector(FMath::FRandRange(-DropSpread, DropSpread), FMath::FRandRange(-DropSpread, DropSpread), 0.0);

	const FTransform MeshTransform = Mesh->GetComponentTransform();
	const FVector Location = MeshTransform.TransformPosition(Offset);
	const FVector Nose = MeshTransform.TransformVectorNoScale(FVector::YAxisVector);
	const FRotator Rotation(0.0, Nose.Rotation().Yaw, 0.0);

	FActorSpawnParameters Params;
	// Nudge out of anything already there (including an earlier enemy) instead of overlapping it.
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APawn* Enemy = GetWorld()->SpawnActor<APawn>(EnemyClass, Location, Rotation, Params);
	if (!IsValid(Enemy))
	{
		return;
	}
	if (!Enemy->GetController())
	{
		Enemy->SpawnDefaultController();
	}
	if (ACharacter* Character = Cast<ACharacter>(Enemy); Character && (CargoLaunchForwardSpeed > 0.0f || CargoLaunchUpSpeed > 0.0f))
	{
		const FVector LaunchVelocity = Rotation.Vector() * CargoLaunchForwardSpeed + FVector::UpVector * CargoLaunchUpSpeed;
		Character->LaunchCharacter(LaunchVelocity, true, true);
	}
	DroppedEnemies.Add(Enemy);
}

void UTerDropshipComponent::FinishDelivery()
{
	SetState(ETerDropshipState::Finished);
	AActor* Owner = GetOwner();
	const FTransform FinalTransform = Owner->GetActorTransform();
	const bool bWasHidden = Owner->IsHidden();
	ClearSequence();
	Owner->SetActorTransform(FinalTransform);
	if (bHideAfterDeparture)
	{
		SetDropshipHidden(true);
	}
	else
	{
		Owner->SetActorHiddenInGame(bWasHidden);
	}
	SetComponentTickEnabled(false);
	OnDeliveryFinished.Broadcast();
	OnDeliveryEndedNative.Broadcast(this);
}

void UTerDropshipComponent::SetDropshipHidden(bool bHidden)
{
	AActor* Owner = GetOwner();
	TArray<AActor*> Attached;
	Owner->GetAttachedActors(Attached, true, true);
	Owner->SetActorHiddenInGame(bHidden);
	Owner->SetActorEnableCollision(!bHidden);
	for (AActor* Actor : Attached)
	{
		if (IsValid(Actor))
		{
			Actor->SetActorHiddenInGame(bHidden);
		}
	}
	// Nothing moves while hidden and idle; tick resumes with the next delivery.
	SetComponentTickEnabled(!bHidden && State != ETerDropshipState::Idle && State != ETerDropshipState::Finished);
}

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
