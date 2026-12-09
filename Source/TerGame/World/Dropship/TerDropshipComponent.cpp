#include "World/Dropship/TerDropshipComponent.h"

#include "Camera/CameraShakeSourceComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TerLogChannels.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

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
	CargoBaseFloor = FindObjectFast<UPrimitiveComponent>(Owner, CargoBaseFloorName);
	CargoSpawnVolume = FindObjectFast<UPrimitiveComponent>(Owner, SpawnCollisionBoxName);
	if (UPrimitiveComponent* Volume = CargoSpawnVolume.Get(); Volume && Volume != CargoBaseFloor.Get())
	{
		Volume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Volume->SetCanEverAffectNavigation(false);
	}
	InitializeCargoFloors();
	// Preload sequences and cargo so the dialogue trigger never stalls on first use.
	TArray<FSoftObjectPath> Paths;
	if (!DeliverySequence.IsNull()) { Paths.Add(DeliverySequence.ToSoftObjectPath()); }
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		if (!Entry.EnemyClass.IsNull()) { Paths.AddUnique(Entry.EnemyClass.ToSoftObjectPath()); }
	}
	SetDropshipHidden(bHiddenUntilDelivery);
	RegisterDialogueRoute();
	if (Owner->HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}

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
	ResetListener.Unregister();
	UnregisterDialogueRoute();
	ReleaseWalkingCargo();
	// The dropship owns its cargo's lifetime, like a spawner owns its enemy (unloaded with the dropship's level).
	DestroySpawnedCargo();
	if (IsValid(CargoFloorOwner))
	{
		CargoFloorOwner->Destroy();
		CargoFloorOwner = nullptr;
	}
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
		|| (State != ETerDropshipState::Idle && State != ETerDropshipState::Finished) || !WalkingCargo.IsEmpty())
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
	StopDelivery(true);
}

void UTerDropshipComponent::StopDelivery(bool bFailDialogue)
{
	bAutoStartPending = false;
	if (bCancelling)
	{
		return;
	}
	bCancelling = true;
	const bool bWasRunning = State != ETerDropshipState::Idle && State != ETerDropshipState::Finished;
	ReleaseWalkingCargo();
	ClearSequence();
	PendingCargo.Reset();
	SetState(ETerDropshipState::Idle);
	SetDropshipHidden(bHiddenUntilDelivery);
	if (bWasRunning)
	{
		if (bFailDialogue)
		{
			// Cancelled from gameplay before the cargo dropped: the dialogue waiting on it fails.
			CompleteDialogueAction(false, FText::FromString(TEXT("The dropship delivery was cancelled before its cargo dropped.")));
		}
		OnDeliveryEndedNative.Broadcast(this);
	}
	bCancelling = false;
}

void UTerDropshipComponent::DestroySpawnedCargo()
{
	const TArray<TWeakObjectPtr<APawn>> History = MoveTemp(SpawnedCargo);
	SpawnedCargo.Reset();
	for (const TWeakObjectPtr<APawn>& Entry : History)
	{
		APawn* Enemy = Entry.Get();
		if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed())
		{
			continue;
		}
		AController* Controller = Enemy->GetController();
		Enemy->Destroy();
		if (IsValid(Controller) && !Controller->IsPlayerController() && !Controller->IsActorBeingDestroyed())
		{
			Controller->Destroy();
		}
	}
}

void UTerDropshipComponent::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	AActor* Owner = GetOwner();
	if (Message.World != GetWorld() || !IsValid(Owner) || !Owner->HasAuthority() || Owner->IsActorBeingDestroyed())
	{
		return;
	}

	// The event host stops its dialogue on the same reset and releases the request itself; failing the
	// Action here would let the dialogue react before that stop when this listener runs first.
	StopDelivery(false);
	DestroySpawnedCargo();
	DroppedEnemies.Reset();
	DropIndex = 0;
	// A finished flight leaves the owner where the sequence ended; the next delivery starts from the placement.
	if (IsValid(Mesh) && (!Owner->GetActorLocation().Equals(InitialPlacementTransform.GetLocation())
		|| !Owner->GetActorQuat().Equals(InitialPlacementTransform.GetRotation())))
	{
		Owner->SetActorLocationAndRotation(InitialPlacementTransform.GetLocation(), InitialPlacementTransform.GetRotation(),
			false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UTerDropshipComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(Mesh) || DeltaTime <= UE_SMALL_NUMBER)
	{
		return;
	}
	if (State == ETerDropshipState::AfterDrop || State == ETerDropshipState::Departing || State == ETerDropshipState::Finished)
	{
		if (!WalkingCargo.IsEmpty())
		{
			UpdateCargoWalks(DeltaTime);
		}
		if (State == ETerDropshipState::Finished)
		{
			SetComponentTickEnabled(!WalkingCargo.IsEmpty());
			return;
		}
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

	if (State == ETerDropshipState::Arriving && Player->IsPaused() && Player->GetCurrentTime().Time >= ArrivalFrame)
	{
		if (!bCargoStaged)
		{
			if (!PendingCargo.IsEmpty() && PreloadHandle.IsValid() && !PreloadHandle->HasLoadCompleted())
			{
				return;
			}
			bCargoStaged = true;
			SetCargoFloorCollision(CargoWalkDistance > 0.0f);
			SpawnCargoBatch();
			if (State != ETerDropshipState::Arriving || !IsValid(SequenceActor) || SequenceActor->GetSequencePlayer() != Player)
			{
				return;
			}
			OnArrived.Broadcast();
			if (State != ETerDropshipState::Arriving || !IsValid(SequenceActor) || SequenceActor->GetSequencePlayer() != Player)
			{
				return;
			}
		}
		if (Player->GetCurrentTime().Time < DropFrame)
		{
			Player->PlayTo(FMovieSceneSequencePlaybackParams(DropFrame, EUpdatePositionMethod::Play), {});
			return;
		}
		DropTimer = 0.0f;
		CargoActivateZoneExtent = FVector::ZeroVector;
		if (const UBoxComponent* Zone = FindObjectFast<UBoxComponent>(GetOwner(), CargoActivateZoneName))
		{
			CargoActivateZoneTransform = FTransform(Zone->GetComponentQuat(), Zone->GetComponentLocation());
			CargoActivateZoneExtent = Zone->GetScaledBoxExtent();
		}
		CargoRefillRetryAt = 0.0f;
		NextCargoStartBySocket.Reset();
		SetState(ETerDropshipState::Dropping);
		Player->PlayTo(FMovieSceneSequencePlaybackParams(DepartFrame, EUpdatePositionMethod::Play), {});
		return;
	}

	if (State == ETerDropshipState::Dropping)
	{
		DropTimer += DeltaTime;
		const bool bTimedOut = DropTimer >= CargoWalkTimeout;
		const auto IsAwaitingDrop = [](const FCargoWalk& Walk) { return !Walk.bEnteredActivateZone; };
		if (!bTimedOut && !PendingCargo.IsEmpty() && DropTimer >= CargoRefillRetryAt
			&& !WalkingCargo.ContainsByPredicate(IsAwaitingDrop))
		{
			NextCargoStartBySocket.Reset();
			SpawnCargoBatch();
			if (!WalkingCargo.ContainsByPredicate(IsAwaitingDrop))
			{
				CargoRefillRetryAt = DropTimer + FMath::Max(0.1f, CargoSocketStartInterval);
			}
		}
		if (State == ETerDropshipState::Dropping && !bTimedOut)
		{
			UpdateCargoWalks(DeltaTime);
		}
		if (State == ETerDropshipState::Dropping && (bTimedOut || (PendingCargo.IsEmpty() && !WalkingCargo.ContainsByPredicate(IsAwaitingDrop))))
		{
			SetState(ETerDropshipState::AfterDrop);
			if (bTimedOut)
			{
				UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo drop timed out with %d queued and %d walking."),
					*GetPathName(), PendingCargo.Num(), WalkingCargo.Num());
				PendingCargo.Reset();
				for (FCargoWalk& Walk : WalkingCargo)
				{
					if (ACharacter* Character = Walk.Character.Get(); Character && !Walk.bEnteredActivateZone)
					{
						Walk.bReleasedToFall = true;
						Character->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
						if (CargoActivateZoneExtent.IsNearlyZero())
						{
							DroppedEnemies.AddUnique(Character);
						}
					}
				}
			}
			if (CargoActivateZoneExtent.IsNearlyZero())
			{
				ReleaseWalkingCargo();
			}
			else
			{
				SetCargoFloorCollision(false);
			}
			if (bTimedOut && State == ETerDropshipState::AfterDrop && IsValid(SequenceActor)
				&& SequenceActor->GetSequencePlayer() == Player)
			{
				Player->Pause();
				Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(DepartFrame, EUpdatePositionMethod::Jump));
			}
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
