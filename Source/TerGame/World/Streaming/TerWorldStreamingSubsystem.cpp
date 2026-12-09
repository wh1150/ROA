#include "World/Streaming/TerWorldStreamingSubsystem.h"

#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "TerLogChannels.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace TerWorldStreamingSubsystemPrivate
{
	constexpr double SettlementTimeoutSeconds = 60.0;
	constexpr float PlacementTimeoutSeconds = 60.0f;
	constexpr double RestorationTimeoutSeconds = 60.0;
	constexpr double PlayerWorldStreamingTimeoutSeconds = 30.0;
	constexpr float PollIntervalSeconds = 0.05f;

	// Goals are written through engine flags that take effect on later frames. Readiness is not judged sooner.
	constexpr uint64 ReadinessGraceFrames = 2;

	EDataLayerRuntimeState ToDataLayerState(const FTerStreamingGoal& Goal)
	{
		if (Goal.bVisible)
		{
			return EDataLayerRuntimeState::Activated;
		}

		if (Goal.bLoaded)
		{
			return EDataLayerRuntimeState::Loaded;
		}

		return EDataLayerRuntimeState::Unloaded;
	}

	FTerStreamingGoal FromDataLayerState(EDataLayerRuntimeState State)
	{
		FTerStreamingGoal Goal;
		Goal.bLoaded = State != EDataLayerRuntimeState::Unloaded;
		Goal.bVisible = State == EDataLayerRuntimeState::Activated;
		return Goal;
	}

	/** A request owner is either the host actor or one of its components. */
	const AActor* ResolveHostActor(const UObject* Owner)
	{
		if (const UActorComponent* Component = Cast<UActorComponent>(Owner))
		{
			return Component->GetOwner();
		}

		return Cast<AActor>(Owner);
	}

	void ClampToHardDeadline(FTerWorldStreamingRequest& Request)
	{
		if (Request.HardDeadline > 0.0)
		{
			Request.Deadline = FMath::Min(Request.Deadline, Request.HardDeadline);
		}
	}
}

bool FTerWorldStreamingRequest::IsActive() const
{
	return Status == ETerWorldStreamingStatus::Pending || Status == ETerWorldStreamingStatus::Ready;
}

bool UTerWorldStreamingSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTerWorldStreamingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UTerWorldResetSubsystem>();
	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetWorld()->GetGameInstance()))
	{
		ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	}
}

void UTerWorldStreamingSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	for (ULevelStreaming* Level : InWorld.GetStreamingLevels())
	{
		if (Level)
		{
			InitialLevels.Add(
				TerWorldStreamingLevelState::GetLevelKey(Level),
				TerWorldStreamingLevelState::GetRequestedGoal(Level));
		}
	}
}

void UTerWorldStreamingSubsystem::Deinitialize()
{
	bEnding = true;
	EndVolumeControl(false);
	ResetListener.Unregister();
	GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	for (TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		if (Pair.Value.AssetLoad)
		{
			Pair.Value.AssetLoad->CancelHandle();
		}
		DestroySource(Pair.Value.Source);
	}
	DestroySource(ActiveAreaSource);
	for (AActor* Source : RestorationSources)
	{
		DestroySource(Source);
	}
	RestorationSources.Reset();
	ActiveAreaSource = nullptr;
	Requests.Reset();
	States.Reset();
	OnRequestFinished.Clear();
	OnRestorationFinished.Clear();
	Super::Deinitialize();
}

bool UTerWorldStreamingSubsystem::TryAcquireTransition(UObject* Owner, FGuid RequestId, bool bDeferStreamingGC)
{
	if (!IsValid(Owner) || Owner->GetWorld() != GetWorld() || !RequestId.IsValid()
		|| bEnding || bRestoring || bRestorationFailed || IsTransitionHeld())
	{
		return false;
	}

	if (bDeferStreamingGC && !GCDeferral.AcquireLease())
	{
		return false;
	}

	TransitionOwner = Owner;
	TransitionId = RequestId;
	Volumes.Suspend(*GetWorld());
	Wake();
	return true;
}

void UTerWorldStreamingSubsystem::ReleaseTransition(UObject* Owner, FGuid RequestId)
{
	if (TransitionOwner == Owner && TransitionId == RequestId)
	{
		TransitionOwner.Reset();
		TransitionId.Invalidate();
		EndVolumeControl(true);
	}
}

bool UTerWorldStreamingSubsystem::IsTransitionHeld() const
{
	return TransitionId.IsValid();
}

bool UTerWorldStreamingSubsystem::SetTransitionDestination(
	UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, FText& Error)
{
	return SetVolumeDestination(Owner, ViewPlayer, ViewLocation, true, Error);
}

bool UTerWorldStreamingSubsystem::SetVolumeDestination(
	UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, bool bDeferStreamingGC, FText& Error)
{
	UWorld* World = GetWorld();

	const bool bValidViewpoint = IsValid(ViewPlayer)
		&& ViewPlayer->GetWorld() == World
		&& !ViewLocation.ContainsNaN();
	if (!Volumes.CanSetDestination(*World) || TransitionOwner != Owner || !bValidViewpoint)
	{
		Error = FText::FromString(TEXT("Destination volume lookup requires a valid viewpoint and the current suspended transition."));
		return false;
	}

	if (bDeferStreamingGC && !GCDeferral.AcquireLease())
	{
		Error = FText::FromString(TEXT("Could not suspend per-level streaming GC for the transition."));
		return false;
	}

	const AActor* Host = TerWorldStreamingSubsystemPrivate::ResolveHostActor(TransitionOwner.Get());
	if (!Volumes.SetDestination(*World, ViewPlayer, ViewLocation, Host, Error))
	{
		RestoreVolumeTargets();
		return false;
	}

	return true;
}

bool UTerWorldStreamingSubsystem::RefreshTransitionVolumes(FGuid RequestId, const FVector& ViewLocation, FText& Error)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request || !Request->bActivation || Request->Status != ETerWorldStreamingStatus::Ready)
	{
		Error = FText::FromString(TEXT("Volume refresh requires a ready activation request."));
		return false;
	}

	if (!Request->bUsesVolumes)
	{
		return true;
	}

	if (Request->VolumeTransitionId != TransitionId)
	{
		Error = FText::FromString(TEXT("The volume activation belongs to an expired transition."));
		return false;
	}

	if (!SetTransitionDestination(Request->Owner.Get(), Volumes.GetViewPlayer(), ViewLocation, Error))
	{
		return false;
	}

	ApplyVolumeTargets();
	if (Volumes.AreTargetsReady(Error))
	{
		return true;
	}

	if (Error.IsEmpty())
	{
		Request->Status = ETerWorldStreamingStatus::Pending;
		Request->bNotify = false;
		Request->EarliestFrame = GFrameCounter + TerWorldStreamingSubsystemPrivate::ReadinessGraceFrames;

		// Keep the original activation deadline even when a moving camera discovers another volume.
		Wake();
	}

	return false;
}

void UTerWorldStreamingSubsystem::LimitRequestDeadline(FGuid RequestId, double Deadline)
{
	if (FTerWorldStreamingRequest* Request = Requests.Find(RequestId))
	{
		Request->HardDeadline = Deadline;
		Request->Deadline = FMath::Min(Request->Deadline, Deadline);
	}
}

void UTerWorldStreamingSubsystem::SetTransitionMovementStarted(UObject* Owner, FGuid RequestId)
{
	if (TransitionOwner == Owner && TransitionId == RequestId && Volumes.HasDestination())
	{
		Volumes.SetMovementStarted(true);
	}
}

void UTerWorldStreamingSubsystem::RestoreTransitionSource(UObject* Owner, FGuid RequestId)
{
	if (TransitionOwner == Owner && TransitionId == RequestId && !Volumes.IsCommitted())
	{
		Volumes.SetMovementStarted(false);
		GCDeferral.End();
		RestoreVolumeTargets();
		Wake();
	}
}

bool UTerWorldStreamingSubsystem::RequestTransitionGarbageCollection(FGuid RequestId, double Deadline)
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request
		|| !IsCurrentVolumeRequest(*Request)
		|| Request->Status != ETerWorldStreamingStatus::Completed
		|| !GCDeferral.IsLeaseHeld())
	{
		return false;
	}

	if (!GCDeferral.IsWaiting())
	{
		GCDeferral.BeginWait(TransitionId, Deadline);
		Wake();
		GCDeferral.Poll();
	}

	return true;
}

bool UTerWorldStreamingSubsystem::IsTransitionGarbageCollectionReady(FGuid RequestId)
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request || Request->VolumeTransitionId != TransitionId)
	{
		return false;
	}

	if (!GCDeferral.IsLeaseHeld())
	{
		// External volume control interruption already released our GC scope.
		return true;
	}

	GCDeferral.Poll();
	return GCDeferral.IsReady();
}

bool UTerWorldStreamingSubsystem::IsCurrentVolumeRequest(const FTerWorldStreamingRequest& Request) const
{
	return Request.bUsesVolumes && Request.VolumeTransitionId == TransitionId;
}

void UTerWorldStreamingSubsystem::ApplyVolumeTargets()
{
	Volumes.Apply([this](FName LevelKey)
	{
		MarkSourceReleaseStarted(LevelKey);
	});
}

void UTerWorldStreamingSubsystem::MarkSourceReleaseStarted(FName LevelKey)
{
	for (TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		FTerWorldStreamingRequest& Request = Pair.Value;

		// A commit that failed on its deadline in this Poll still issues the unload (movement keeps the
		// commit phase), so it must be recorded before the end-of-Poll failure notification.
		const bool bPendingOrFailed = Request.Status == ETerWorldStreamingStatus::Pending
			|| Request.Status == ETerWorldStreamingStatus::Failed;
		if (Request.bCommit && IsCurrentVolumeRequest(Request) && bPendingOrFailed)
		{
			Request.bSourceReleaseStarted = true;
			Request.SourceReleaseLevel = LevelKey;
		}
	}
}

void UTerWorldStreamingSubsystem::RestoreVolumeTargets()
{
	// A world reset hands volume levels back to the engine instead of the departure snapshot.
	if (bRestoring)
	{
		return;
	}

	Volumes.Restore();
}

void UTerWorldStreamingSubsystem::HandleVolumeRequestEnded()
{
	GCDeferral.End();

	if (!Volumes.IsCommitted() && !Volumes.HasMovementStarted())
	{
		RestoreVolumeTargets();
	}
}

void UTerWorldStreamingSubsystem::EndVolumeControl(bool bResume)
{
	GCDeferral.End();

	if (Volumes.End(*GetWorld(), bResume))
	{
		Wake();
	}
}

bool UTerWorldStreamingSubsystem::IsRestoring() const
{
	return bRestoring;
}

FGuid UTerWorldStreamingSubsystem::GetRestorationId() const
{
	return RestorationId;
}

bool UTerWorldStreamingSubsystem::HasRestorationFailed() const
{
	return bRestorationFailed;
}

FGuid UTerWorldStreamingSubsystem::RequestPreload(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition)
{
	return StartRequest(Owner, FlowId, Definition, false);
}

FGuid UTerWorldStreamingSubsystem::RequestActivation(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition)
{
	return StartRequest(Owner, FlowId, Definition, true);
}

FGuid UTerWorldStreamingSubsystem::StartRequest(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition, bool bActivation)
{
	const FGuid Id = FGuid::NewGuid();
	FTerWorldStreamingRequest& Request = Requests.Add(Id);
	Request.Owner = Owner;
	Request.FlowId = FlowId;
	Request.Definition = Definition;
	Request.bActivation = bActivation;
	Request.bUsesVolumes = Owner == TransitionOwner && Volumes.HasDestination();
	Request.VolumeTransitionId = TransitionId;

	FText ValidationError;
	if (!ValidateRequest(Owner, FlowId, Definition, bActivation, ValidationError))
	{
		FailRequest(Id, ValidationError);
		return Id;
	}

	Request.Deadline = FPlatformTime::Seconds() + Definition->LoadTimeout;
	if (Request.bUsesVolumes && bActivation)
	{
		Volumes.BeginActivation();
	}

	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<UDataLayerAsset>& Layer : Definition->ShowDataLayers)
	{
		Paths.AddUnique(Layer.ToSoftObjectPath());
	}
	for (const TSoftObjectPtr<UDataLayerAsset>& Layer : Definition->HideDataLayers)
	{
		Paths.AddUnique(Layer.ToSoftObjectPath());
	}

	if (!Paths.IsEmpty())
	{
		Request.AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
		if (!Request.AssetLoad)
		{
			FailRequest(Id, FText::FromString(TEXT("Could not request Data Layer asset loading.")));
		}
	}

	Wake();
	return Id;
}

bool UTerWorldStreamingSubsystem::ValidateRequest(
	UObject* Owner, FGuid FlowId, const UTerWorldStreamingDefinition* Definition, bool bActivation, FText& Error) const
{
	const UWorld* World = GetWorld();

	if (!IsValid(Owner) || Owner->GetWorld() != World || !FlowId.IsValid())
	{
		Error = FText::FromString(TEXT("Invalid streaming request: the owner must be a valid object of this world and the flow id must be set."));
		return false;
	}

	if (World->GetNetMode() == NM_Client || bEnding || bRestoring || bRestorationFailed)
	{
		Error = FText::FromString(TEXT("World streaming is unavailable: client world, shutdown, or world restoration in progress or failed."));
		return false;
	}

	if (bActivation && TransitionOwner != Owner)
	{
		Error = FText::FromString(TEXT("Activation requires the area transition to be held by the same owner."));
		return false;
	}

	if (!IsValid(Definition))
	{
		Error = FText::FromString(TEXT("Invalid streaming request: the definition is missing."));
		return false;
	}

	const bool bValidLoadTimeout = FMath::IsFinite(Definition->LoadTimeout) && Definition->LoadTimeout > 0.0f;
	const bool bValidActivationTimeout = FMath::IsFinite(Definition->ActivationTimeout) && Definition->ActivationTimeout > 0.0f;
	if (!bValidLoadTimeout || !bValidActivationTimeout)
	{
		Error = FText::FromString(FString::Printf(
			TEXT("Streaming definition '%s' needs positive, finite LoadTimeout and ActivationTimeout."),
			*Definition->GetPathName()));
		return false;
	}

	const bool bDefinitionForWorldPartition = Definition->Mode == ETerWorldStreamingMode::WorldPartition;
	if (bDefinitionForWorldPartition != World->IsPartitionedWorld())
	{
		Error = FText::FromString(FString::Printf(
			TEXT("Streaming definition '%s' mode does not match this world (Sublevel vs World Partition)."),
			*Definition->GetPathName()));
		return false;
	}

	return true;
}

bool UTerWorldStreamingSubsystem::RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error)
{
	const FString Package = Target.ToSoftObjectPath().GetLongPackageName();
	Key = FName(*Package);

	ULevelStreaming* Found = nullptr;
	for (ULevelStreaming* Level : GetWorld()->GetStreamingLevels())
	{
		if (Level && TerWorldStreamingLevelState::GetLevelKey(Level) == Key)
		{
			Found = Level;
			break;
		}
	}

	const FTerStreamingGoal* InitialGoal = InitialLevels.Find(Key);
	if (!Found || !InitialGoal || !Found->EditorStreamingVolumes.IsEmpty()
		|| (bHiding && Found->IsA<ULevelStreamingAlwaysLoaded>()))
	{
		Error = FText::FromString(FString::Printf(TEXT("Level '%s' is missing, volume-controlled, or Always Loaded terrain cannot be hidden."), *Package));
		return false;
	}

	if (!States.Contains(Key))
	{
		FTerWorldStreamingState State;
		State.Level = Found;
		State.DefaultGoal.bLoaded = InitialGoal->bLoaded;
		State.DefaultGoal.bVisible = InitialGoal->bVisible;
		State.CommittedGoal = TerWorldStreamingLevelState::GetRequestedGoal(Found);
		States.Add(Key, State);
	}

	return true;
}

bool UTerWorldStreamingSubsystem::ValidateTransitionHost(
	UObject* RequestOwner, const UTerWorldStreamingDefinition* Definition, FText& Error) const
{
	const AActor* HostActor = TerWorldStreamingSubsystemPrivate::ResolveHostActor(RequestOwner);
	if (!HostActor || !Definition || Definition->Mode != ETerWorldStreamingMode::Sublevel)
	{
		return true;
	}

	const FString HostPackage = UWorld::RemovePIEPrefix(HostActor->GetLevel()->GetOutermost()->GetName());
	for (const TSoftObjectPtr<UWorld>& Target : Definition->HideLevels)
	{
		if (Target.ToSoftObjectPath().GetLongPackageName() == HostPackage)
		{
			Error = FText::FromString(FString::Printf(
				TEXT("Transition host '%s' cannot be placed in hidden level '%s'."),
				*HostActor->GetPathName(), *HostPackage));
			return false;
		}
	}
	return true;
}

bool UTerWorldStreamingSubsystem::RegisterDataLayer(UDataLayerAsset* Target, FName& Key, FText& Error)
{
	UDataLayerManager* Manager = GetWorld()->GetDataLayerManager();
	const UDataLayerInstance* Instance = Manager && Target ? Manager->GetDataLayerInstanceFromAsset(Target) : nullptr;
	if (!Instance || !Instance->IsRuntime())
	{
		Error = FText::FromString(TEXT("Data Layer is missing from this world or is not a Runtime Data Layer."));
		return false;
	}

	Key = FName(*Target->GetPathName());
	if (!States.Contains(Key))
	{
		FTerWorldStreamingState State;
		State.DataLayer = Target;
		State.DefaultGoal = TerWorldStreamingSubsystemPrivate::FromDataLayerState(Instance->GetInitialRuntimeState());
		State.CommittedGoal = TerWorldStreamingSubsystemPrivate::FromDataLayerState(Instance->GetRuntimeState());
		States.Add(Key, State);
	}

	return true;
}

bool UTerWorldStreamingSubsystem::ResolveTargets(FTerWorldStreamingRequest& Request, FText& Error)
{
	UTerWorldStreamingDefinition* Definition = Request.Definition;
	if (!ValidateTransitionHost(Request.Owner.Get(), Definition, Error))
	{
		return false;
	}
	for (int32 TargetGroup = 0; TargetGroup < 2; ++TargetGroup)
	{
		const bool bHide = TargetGroup == 1;
		TArray<FName>& Keys = bHide ? Request.Hide : Request.Show;
		if (Definition->Mode == ETerWorldStreamingMode::Sublevel)
		{
			for (const TSoftObjectPtr<UWorld>& Target : bHide ? Definition->HideLevels : Definition->ShowLevels)
			{
				FName Key;
				if (!RegisterLevel(Target, bHide, Key, Error))
				{
					return false;
				}
				Keys.AddUnique(Key);
			}
		}
		else
		{
			for (const TSoftObjectPtr<UDataLayerAsset>& Target : bHide ? Definition->HideDataLayers : Definition->ShowDataLayers)
			{
				FName Key;
				if (!RegisterDataLayer(Target.Get(), Key, Error))
				{
					return false;
				}
				Keys.AddUnique(Key);
			}
		}
	}
	for (FName Key : Request.Hide)
	{
		if (Request.Show.Contains(Key))
		{
			Error = FText::FromString(TEXT("A streaming target cannot be both shown and hidden."));
			return false;
		}
	}
	if (Definition->Mode == ETerWorldStreamingMode::WorldPartition)
	{
		if (Definition->StreamingLocation.ContainsNaN() || Definition->RestorationLocation.ContainsNaN()
			|| !FMath::IsFinite(Definition->StreamingRadius) || Definition->StreamingRadius <= 0.0f)
		{
			Error = FText::FromString(TEXT("Invalid World Partition destination coverage."));
			return false;
		}
		Request.Source = CreateSource(Definition->StreamingLocation, Definition->StreamingRadius, Request.bActivation);
		if (!Request.Source)
		{
			Error = FText::FromString(TEXT("Could not create destination streaming source."));
			return false;
		}
		const FSoftObjectPath DefinitionPath(Definition);
		// A covered placement already targets the place the player returns to, so it needs no separate baseline.
		const bool bNeedsBaseline = Request.bActivation && Definition != PlacementDefinition;
		if (bNeedsBaseline && !RestorationDefinitions.Contains(DefinitionPath))
		{
			AActor* BaselineSource = CreateSource(Definition->RestorationLocation, Definition->StreamingRadius, true);
			if (!BaselineSource)
			{
				Error = FText::FromString(TEXT("Could not create baseline restoration coverage."));
				return false;
			}
			BaselineSource->FindComponentByClass<UWorldPartitionStreamingSourceComponent>()->DisableStreamingSource();
			RestorationSources.Add(BaselineSource);
			RestorationDefinitions.Add(DefinitionPath);
		}
	}

	Request.bResolved = true;
	Request.EarliestFrame = GFrameCounter + TerWorldStreamingSubsystemPrivate::ReadinessGraceFrames;
	if (Request.bActivation)
	{
		ApplyActivationDeadline(Request);
	}
	else
	{
		TerWorldStreamingSubsystemPrivate::ClampToHardDeadline(Request);
	}

	return true;
}

void UTerWorldStreamingSubsystem::ApplyActivationDeadline(FTerWorldStreamingRequest& Request) const
{
	Request.Deadline = FPlatformTime::Seconds() + Request.Definition->ActivationTimeout;
	TerWorldStreamingSubsystemPrivate::ClampToHardDeadline(Request);
}

FTerStreamingGoal UTerWorldStreamingSubsystem::GetDesiredGoal(FName Key) const
{
	FTerStreamingGoal Goal = States.FindChecked(Key).CommittedGoal;

	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		if (!Request.bResolved || !Request.Owner.IsValid() || !Request.IsActive())
		{
			continue;
		}

		if (Request.Show.Contains(Key))
		{
			Goal.bLoaded = true;
			Goal.bVisible |= Request.bActivation;
		}
	}

	// A committing Hide outranks every Show of the same target.
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		const bool bCommitting = Request.bCommit
			&& Request.bResolved
			&& Request.Owner.IsValid()
			&& Request.Status == ETerWorldStreamingStatus::Pending;
		if (bCommitting && Request.Hide.Contains(Key))
		{
			Goal.bLoaded = !Request.Definition->bUnloadHiddenTargets;
			Goal.bVisible = false;
		}
	}

	return Goal;
}

FTerStreamingGoal UTerWorldStreamingSubsystem::GetExpectedGoal(
	const FTerWorldStreamingRequest& Request, FName Key, bool bHideTarget) const
{
	FTerStreamingGoal Goal;
	if (bHideTarget)
	{
		Goal.bLoaded = !Request.Definition->bUnloadHiddenTargets;
		Goal.bVisible = false;
		return Goal;
	}

	// A preload does not decide visibility, so it waits for the visibility that is actually being applied.
	Goal.bLoaded = true;
	Goal.bVisible = Request.bActivation || GetDesiredGoal(Key).bVisible;
	return Goal;
}

void UTerWorldStreamingSubsystem::ApplyTargets()
{
	ApplyVolumeTargets();

	for (TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		const FTerStreamingGoal Goal = GetDesiredGoal(Pair.Key);

		if (ULevelStreaming* Level = Pair.Value.Level.Get())
		{
			// Explicit targets always stream asynchronously once registered. Unlike volume-controlled
			// levels, their original block flags are not restored.
			Level->bShouldBlockOnLoad = false;
			Level->bShouldBlockOnUnload = false;
			RecordAppliedLevelTarget(Pair.Key, Goal);
			Level->SetShouldBeVisible(Goal.bVisible);
			Level->SetShouldBeLoaded(Goal.bLoaded);
		}
		else if (UDataLayerManager* Manager = GetWorld()->GetDataLayerManager())
		{
			const EDataLayerRuntimeState Desired = TerWorldStreamingSubsystemPrivate::ToDataLayerState(Goal);
			const UDataLayerInstance* Layer = Manager->GetDataLayerInstanceFromAsset(Pair.Value.DataLayer);
			if (Layer && Layer->GetRuntimeState() != Desired)
			{
				Manager->SetDataLayerInstanceRuntimeState(Layer, Desired);
			}
		}
	}
}

void UTerWorldStreamingSubsystem::RecordAppliedLevelTarget(FName Key, const FTerStreamingGoal& Goal)
{
	for (TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		FTerWorldStreamingRequest& Request = Pair.Value;
		if (!Request.bActivation || Request.Owner != TransitionOwner || !Request.IsActive())
		{
			continue;
		}

		const bool bHidesKey = Request.bCommit && Request.Hide.Contains(Key);
		if (!Request.Show.Contains(Key) && !bHidesKey)
		{
			continue;
		}

		Request.AppliedLevelTargets.Add(Key, Goal);
		if (bHidesKey && !Goal.bVisible)
		{
			Request.bSourceReleaseStarted = true;
			Request.SourceReleaseLevel = Key;
		}
	}
}

void UTerWorldStreamingSubsystem::PreserveAppliedTransitionTargets(const FTerWorldStreamingRequest& Request)
{
	if (!Request.bSourceReleaseStarted || !Volumes.HasMovementStarted() || bRestoring
		|| Request.VolumeTransitionId != TransitionId || Request.Owner != TransitionOwner)
	{
		return;
	}

	// Failed requests stop contributing before the receiver is notified. Keep the applied arrival
	// and departure goals now so the next poll cannot apply the original source snapshot.
	for (const TPair<FName, FTerStreamingGoal>& Pair : Request.AppliedLevelTargets)
	{
		if (FTerWorldStreamingState* State = States.Find(Pair.Key))
		{
			State->CommittedGoal = Pair.Value;
		}
	}
}

bool UTerWorldStreamingSubsystem::IsTargetReady(FName Key, const FTerStreamingGoal& Goal, FText& Error) const
{
	const FTerWorldStreamingState& State = States.FindChecked(Key);
	if (ULevelStreaming* Level = State.Level.Get())
	{
		return TerWorldStreamingLevelState::IsLevelReady(Level, Goal, Error);
	}

	UDataLayerManager* Manager = GetWorld()->GetDataLayerManager();
	const UDataLayerInstance* Layer = Manager ? Manager->GetDataLayerInstanceFromAsset(State.DataLayer) : nullptr;
	if (!Layer)
	{
		Error = FText::FromString(TEXT("Streaming target left the world."));
		return false;
	}

	const EDataLayerRuntimeState Desired = TerWorldStreamingSubsystemPrivate::ToDataLayerState(Goal);
	return Layer->GetRuntimeState() == Desired && Layer->GetEffectiveRuntimeState() == Desired;
}

bool UTerWorldStreamingSubsystem::IsSettled() const
{
	FText VolumeError;
	if (!Volumes.AreTargetsReady(VolumeError))
	{
		return false;
	}
	if (bRestoring && GFrameCounter < RestorationEarliestFrame)
	{
		return false;
	}
	TArray<AActor*, TInlineAllocator<4>> Sources;
	Sources.Add(ActiveAreaSource);
	for (AActor* Source : RestorationSources)
	{
		Sources.Add(Source);
	}
	for (AActor* Actor : Sources)
	{
		if (IsValid(Actor))
		{
			const UWorldPartitionStreamingSourceComponent* Source = Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>();
			if (Source && Source->IsStreamingSourceEnabled() && !Source->IsStreamingCompleted())
			{
				return false;
			}
		}
	}
	for (const TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		FText Error;
		if (!IsTargetReady(Pair.Key, GetDesiredGoal(Pair.Key), Error))
		{
			return false;
		}
	}
	return true;
}

bool UTerWorldStreamingSubsystem::CommitTransition(FGuid RequestId)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request || !Request->bActivation || Request->Status != ETerWorldStreamingStatus::Ready || bRestoring)
	{
		return false;
	}

	if (Request->bUsesVolumes)
	{
		if (Request->VolumeTransitionId != TransitionId)
		{
			return false;
		}

		// The receiver has already moved and updated the camera cache in this frame.
		APlayerController* ViewPlayer = Volumes.GetViewPlayer();
		FVector ViewLocation = Volumes.GetDestinationViewLocation();
		if (ViewPlayer)
		{
			FRotator Rotation;
			ViewPlayer->GetPlayerViewPoint(ViewLocation, Rotation);
		}

		if (!BeginVolumeCommit(ViewLocation, true))
		{
			return false;
		}
	}

	MarkRequestCommitting(*Request);
	return true;
}

bool UTerWorldStreamingSubsystem::BeginVolumeCommit(const FVector& ViewLocation, bool bDeferStreamingGC)
{
	FText Error;
	if (!SetVolumeDestination(TransitionOwner.Get(), Volumes.GetViewPlayer(), ViewLocation, bDeferStreamingGC, Error)
		|| !Volumes.AreTargetsReady(Error))
	{
		return false;
	}

	Volumes.BeginCommit();
	return true;
}

void UTerWorldStreamingSubsystem::MarkRequestCommitting(FTerWorldStreamingRequest& Request)
{
	Request.bCommit = true;
	Request.EarliestFrame = GFrameCounter + TerWorldStreamingSubsystemPrivate::ReadinessGraceFrames;
	Request.Status = ETerWorldStreamingStatus::Pending;
	Request.bNotify = false;
	ApplyActivationDeadline(Request);
	Wake();
}

FGuid UTerWorldStreamingSubsystem::BeginPlacement(
	UObject* Owner, APlayerController* ViewPlayer, const FVector& Location, FText& Error)
{
	UWorld* World = GetWorld();
	if (!IsValid(ViewPlayer) || ViewPlayer->GetWorld() != World || Location.ContainsNaN())
	{
		Error = FText::FromString(TEXT("Player placement requires a player controller of this world and a finite location."));
		return FGuid();
	}

	const FGuid PlacementTransitionId = FGuid::NewGuid();
	if (!TryAcquireTransition(Owner, PlacementTransitionId))
	{
		Error = FText::FromString(TEXT("Player placement cannot start: a transition is held, or world restoration is in progress or failed."));
		return FGuid();
	}

	// World Partition follows the streaming source of the request instead of streaming volumes.
	const bool bPartitionedWorld = World->IsPartitionedWorld();
	if (!bPartitionedWorld && !SetVolumeDestination(Owner, ViewPlayer, Location, false, Error))
	{
		ReleaseTransition(Owner, PlacementTransitionId);
		return FGuid();
	}

	if (!PlacementDefinition)
	{
		PlacementDefinition = NewObject<UTerWorldStreamingDefinition>(this, NAME_None, RF_Transient);
	}

	PlacementDefinition->Mode = bPartitionedWorld ? ETerWorldStreamingMode::WorldPartition : ETerWorldStreamingMode::Sublevel;
	PlacementDefinition->StreamingLocation = Location;
	PlacementDefinition->RestorationLocation = Location;
	PlacementDefinition->LoadTimeout = TerWorldStreamingSubsystemPrivate::PlacementTimeoutSeconds;
	PlacementDefinition->ActivationTimeout = TerWorldStreamingSubsystemPrivate::PlacementTimeoutSeconds;

	// The placement activates directly: the screen is covered, so there is nothing to hide with a separate preload.
	// StartRequest always returns the id it created. A request it refuses stays in the list as Failed, so the
	// caller sees the failure through GetRequestStatus and releases the lock with EndPlacement.
	PlacementRequestId = StartRequest(Owner, PlacementTransitionId, PlacementDefinition, true);
	return PlacementRequestId;
}

bool UTerWorldStreamingSubsystem::CommitPlacement(UObject* Owner, FGuid RequestId)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request
		|| !RequestId.IsValid()
		|| PlacementRequestId != RequestId
		|| TransitionOwner != Owner
		|| Request->Status != ETerWorldStreamingStatus::Ready
		|| bRestoring)
	{
		return false;
	}

	if (IsCurrentVolumeRequest(*Request))
	{
		// The player now stands at the placement location. Nothing may return to the departure state anymore.
		Volumes.SetMovementStarted(true);

		// The camera has not followed the placed pawn yet, so commit at the placement location.
		if (!BeginVolumeCommit(Volumes.GetDestinationViewLocation(), false))
		{
			return false;
		}
	}

	MarkRequestCommitting(*Request);
	return true;
}

void UTerWorldStreamingSubsystem::EndPlacement(UObject* Owner, FGuid RequestId, bool bPlayerPlaced)
{
	if (!RequestId.IsValid() || PlacementRequestId != RequestId)
	{
		return;
	}

	PlacementRequestId.Invalidate();

	const bool bHoldsTransition = TransitionOwner == Owner && TransitionId.IsValid();
	if (bHoldsTransition && bPlayerPlaced)
	{
		// Cancelling an uncommitted request restores the departure state unless movement has started.
		// A placed player must keep the levels under their feet, whatever happened to the commit.
		Volumes.SetMovementStarted(true);
	}

	CancelRequest(RequestId);

	if (bHoldsTransition)
	{
		ReleaseTransition(Owner, TransitionId);
	}
}

bool UTerWorldStreamingSubsystem::PollPlayerWorldStreaming(
	APlayerController& Controller, double& WaitStartedAt, const TCHAR* TransitionKind)
{
	const UWorld* World = Controller.GetWorld();
	const UWorldPartitionSubsystem* Partition = World && World->IsPartitionedWorld()
		? World->GetSubsystem<UWorldPartitionSubsystem>() : nullptr;
	if (!Partition)
	{
		return true;
	}

	const double Now = FPlatformTime::Seconds();
	const bool bFirstPoll = WaitStartedAt == 0.0;
	if (bFirstPoll)
	{
		WaitStartedAt = Now;
	}

	const double ElapsedSeconds = Now - WaitStartedAt;
	APawn* Pawn = Controller.GetPawn();
	if (bFirstPoll && IsValid(Pawn) && Controller.GetViewTarget() != Pawn)
	{
		// Set the destination viewpoint under cover. Let WP observe it before polling again.
		Controller.SetViewTarget(Pawn);
		return false;
	}

	const bool bSourceEnabled = Controller.IsStreamingSourceEnabled();
	const bool bPawnView = IsValid(Pawn) && Controller.GetViewTarget() == Pawn;
	const bool bTimedOut = ElapsedSeconds >= TerWorldStreamingSubsystemPrivate::PlayerWorldStreamingTimeoutSeconds;
	if (!bTimedOut && bSourceEnabled && (!bPawnView || !Partition->IsStreamingCompleted(&Controller)))
	{
		return false;
	}

	if (bTimedOut)
	{
		UE_LOG(LogTer, Warning,
			TEXT("%s: player world streaming timed out after %.3f s (source enabled: %s, view target is placed pawn: %s). Continuing."),
			TransitionKind, ElapsedSeconds, bSourceEnabled ? TEXT("yes") : TEXT("no"), bPawnView ? TEXT("yes") : TEXT("no"));
	}
	else if (!bSourceEnabled)
	{
		UE_LOG(LogTer, Warning,
			TEXT("%s: continuing after %.3f s without player world streaming readiness because the PC source is disabled."),
			TransitionKind, ElapsedSeconds);
	}

	UE_LOG(LogTer, Log, TEXT("%s: player world streaming wait ended after %.3f s (timed out: %s)."),
		TransitionKind, ElapsedSeconds, bTimedOut ? TEXT("yes") : TEXT("no"));
	return true;
}

FText UTerWorldStreamingSubsystem::DescribeBlockedTargets(const FTerWorldStreamingRequest& Request) const
{
	FString Details;
	if (IsCurrentVolumeRequest(Request))
	{
		Volumes.AppendBlockedTargets(Details);
	}

	for (int32 Group = 0; Group < 2; ++Group)
	{
		const bool bHideGroup = Group == 1;
		if (bHideGroup && !Request.bCommit)
		{
			continue;
		}

		for (FName Key : bHideGroup ? Request.Hide : Request.Show)
		{
			const FTerWorldStreamingState& State = States.FindChecked(Key);
			const FTerStreamingGoal Goal = GetExpectedGoal(Request, Key, bHideGroup);
			FText Error;
			if (IsTargetReady(Key, Goal, Error))
			{
				continue;
			}

			if (State.Level.IsValid())
			{
				Details += TerWorldStreamingLevelState::DescribeLevel(State.Level.Get(), Goal);
			}
			else
			{
				Details += FString::Printf(TEXT("target=%s loaded=%d visible=%d (DataLayer missing or not ready)"), *Key.ToString(), Goal.bLoaded, Goal.bVisible);
			}
			Details += TEXT("; ");
		}
	}

	if (Details.IsEmpty())
	{
		Details = FString::Printf(TEXT("definition=%s resolved=%d source=%s (asset/source preparation or deadline exhausted)"),
			*GetPathNameSafe(Request.Definition), Request.bResolved, *GetNameSafe(Request.Source));
	}
	return FText::FromString(Details);
}

bool UTerWorldStreamingSubsystem::HasTransitionSourceReleaseStarted(FGuid RequestId, FName* OutSourceLevel) const
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (OutSourceLevel)
	{
		*OutSourceLevel = Request ? Request->SourceReleaseLevel : NAME_None;
	}
	return Request && Request->bSourceReleaseStarted;
}

void UTerWorldStreamingSubsystem::FailRequest(FGuid RequestId, const FText& Error)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request)
	{
		return;
	}

	PreserveAppliedTransitionTargets(*Request);
	Request->Status = ETerWorldStreamingStatus::Failed;
	Request->Error = Error;
	if (Request->AssetLoad)
	{
		Request->AssetLoad->CancelHandle();
	}
	Request->bNotify = true;

	if (IsCurrentVolumeRequest(*Request))
	{
		HandleVolumeRequestEnded();
	}

	DestroySource(Request->Source);
	Request->Source = nullptr;
	UE_LOG(LogTer, Warning, TEXT("World streaming %s: %s"), *RequestId.ToString(), *Error.ToString());
	Wake();
}

ETerWorldStreamingStatus UTerWorldStreamingSubsystem::GetRequestStatus(FGuid RequestId, FText& Error) const
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request)
	{
		return ETerWorldStreamingStatus::Cancelled;
	}
	Error = Request->Error;
	return Request->Status;
}

AActor* UTerWorldStreamingSubsystem::CreateSource(const FVector& Location, float Radius, bool bActivated)
{
	FActorSpawnParameters Parameters;
	Parameters.OverrideLevel = GetWorld()->PersistentLevel;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(Location, FRotator::ZeroRotator, Parameters);
	if (!Actor)
	{
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Location);
	UWorldPartitionStreamingSourceComponent* Source = NewObject<UWorldPartitionStreamingSourceComponent>(Actor);
	Source->TargetState = bActivated ? EStreamingSourceTargetState::Activated : EStreamingSourceTargetState::Loaded;
	FStreamingSourceShape Shape;
	Shape.bUseGridLoadingRange = false;
	Shape.Radius = Radius;
	Source->Shapes.Add(Shape);
	Actor->AddInstanceComponent(Source);
	Source->RegisterComponent();
	Source->EnableStreamingSource();
	return Actor;
}

void UTerWorldStreamingSubsystem::DestroySource(AActor* Source)
{
	if (IsValid(Source) && !Source->IsActorBeingDestroyed())
	{
		Source->Destroy();
	}
}

void UTerWorldStreamingSubsystem::CancelRequest(FGuid RequestId)
{
	if (bEnding)
	{
		return;
	}

	if (const FTerWorldStreamingRequest* ExistingRequest = Requests.Find(RequestId))
	{
		PreserveAppliedTransitionTargets(*ExistingRequest);
	}

	FTerWorldStreamingRequest Request;
	if (!Requests.RemoveAndCopyValue(RequestId, Request))
	{
		return;
	}

	if (IsCurrentVolumeRequest(Request))
	{
		HandleVolumeRequestEnded();
	}

	if (Request.AssetLoad)
	{
		Request.AssetLoad->CancelHandle();
	}
	DestroySource(Request.Source);
	Wake();
}

void UTerWorldStreamingSubsystem::ReleaseFlow(UObject* Owner, FGuid FlowId)
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		const FTerWorldStreamingRequest* Request = Requests.Find(Id);
		if (Request && Request->Owner == Owner && Request->FlowId == FlowId && !Request->bActivation)
		{
			CancelRequest(Id);
		}
	}
}

void UTerWorldStreamingSubsystem::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || bEnding || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	bRestoring = true;
	RestorationId = FGuid::NewGuid();
	RestorationEarliestFrame = GFrameCounter + TerWorldStreamingSubsystemPrivate::ReadinessGraceFrames;
	bRestorationFailed = false;
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		CancelRequest(Id);
	}
	TransitionOwner.Reset();
	TransitionId.Invalidate();
	PlacementRequestId.Invalidate();
	// Volume levels have no authored reset baseline: return them to the engine at its live viewpoint.
	EndVolumeControl(true);
	DestroySource(ActiveAreaSource);
	ActiveAreaSource = nullptr;
	for (AActor* Actor : RestorationSources)
	{
		if (IsValid(Actor))
		{
			Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>()->EnableStreamingSource();
		}
	}
	for (TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		// R5 only authors temporary changes. Permanent Save/Progress-derived targets remain a later integration.
		Pair.Value.CommittedGoal = Pair.Value.DefaultGoal;
	}
	RestorationDeadline = FPlatformTime::Seconds() + TerWorldStreamingSubsystemPrivate::RestorationTimeoutSeconds;
	Wake();
}

void UTerWorldStreamingSubsystem::Wake()
{
	if (bEnding)
	{
		return;
	}
	// Every request lifecycle change grants cleanup its own bounded window, independent of request deadlines.
	SettlementDeadline = FPlatformTime::Seconds() + TerWorldStreamingSubsystemPrivate::SettlementTimeoutSeconds;
	if (!GetWorld()->GetTimerManager().IsTimerActive(PollTimer))
	{
		GetWorld()->GetTimerManager().SetTimer(
			PollTimer, this, &ThisClass::Poll, TerWorldStreamingSubsystemPrivate::PollIntervalSeconds, true);
	}
}

void UTerWorldStreamingSubsystem::Poll()
{
	if (bEnding || GetWorld()->bIsTearingDown)
	{
		return;
	}

	Volumes.CheckResume(*GetWorld());
	GCDeferral.Poll();
	PollTransitionGuards();

	const double Now = FPlatformTime::Seconds();
	PollRequestProgress(Now);
	ApplyTargets();
	PollRequestReadiness();
	PollRestoration(Now);

	// State is committed before callbacks; callbacks may release flows or create requests.
	NotifyFinishedRequests();
	StopPollingWhenIdle(Now);
}

void UTerWorldStreamingSubsystem::PollTransitionGuards()
{
	if (Volumes.WasSuspensionChangedExternally(*GetWorld()))
	{
		TArray<FGuid> InterruptedIds;
		Requests.GetKeys(InterruptedIds);
		for (FGuid Id : InterruptedIds)
		{
			const FTerWorldStreamingRequest* Request = Requests.Find(Id);
			if (Request && IsCurrentVolumeRequest(*Request) && Request->IsActive())
			{
				FailRequest(Id, FText::FromString(TEXT("Streaming volume suspension was changed externally.")));
			}
		}

		EndVolumeControl(true);
	}

	if (TransitionId.IsValid() && !TransitionOwner.IsValid())
	{
		TransitionId.Invalidate();
		EndVolumeControl(true);
	}
}

void UTerWorldStreamingSubsystem::PollRequestProgress(double Now)
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest& Request = Requests.FindChecked(Id);
		if (!Request.Owner.IsValid())
		{
			CancelRequest(Id);
			continue;
		}

		if (Request.Status != ETerWorldStreamingStatus::Pending)
		{
			continue;
		}

		if (Now >= Request.Deadline)
		{
			FailRequest(Id, FText::FromString(TEXT("World streaming request timed out: ") + DescribeBlockedTargets(Request).ToString()));
			continue;
		}

		const bool bAssetsLoaded = !Request.AssetLoad || Request.AssetLoad->HasLoadCompleted();
		if (!Request.bResolved && bAssetsLoaded)
		{
			FText Error;
			if (!ResolveTargets(Request, Error))
			{
				FailRequest(Id, Error);
			}
		}
	}
}

void UTerWorldStreamingSubsystem::PollRequestReadiness()
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest& Request = Requests.FindChecked(Id);
		if (Request.Status != ETerWorldStreamingStatus::Pending || !Request.bResolved || GFrameCounter < Request.EarliestFrame)
		{
			continue;
		}

		bool bReady = true;
		FText Error;
		for (FName Key : Request.Show)
		{
			bReady &= IsTargetReady(Key, GetExpectedGoal(Request, Key, false), Error);
		}

		if (Request.bCommit)
		{
			for (FName Key : Request.Hide)
			{
				bReady &= IsTargetReady(Key, GetExpectedGoal(Request, Key, true), Error);
			}
		}

		if (Request.Source)
		{
			const UWorldPartitionStreamingSourceComponent* Source = Request.Source->FindComponentByClass<UWorldPartitionStreamingSourceComponent>();
			bReady &= Source && Source->IsStreamingCompleted();
		}

		if (Request.bUsesVolumes)
		{
			bReady &= Volumes.AreTargetsReady(Error);
		}

		if (!Error.IsEmpty())
		{
			FailRequest(Id, Error);
			continue;
		}

		if (!bReady)
		{
			continue;
		}

		Request.Status = Request.bCommit ? ETerWorldStreamingStatus::Completed : ETerWorldStreamingStatus::Ready;
		Request.bNotify = true;
		Wake();
		if (Request.bCommit)
		{
			CompleteCommit(Request);
		}
	}
}

void UTerWorldStreamingSubsystem::CompleteCommit(FTerWorldStreamingRequest& Request)
{
	// Only the commit of the current transition finishes its volume takeover.
	if (IsCurrentVolumeRequest(Request))
	{
		Volumes.MarkCommitted();
	}

	for (FName Key : Request.Show)
	{
		FTerStreamingGoal& Committed = States[Key].CommittedGoal;
		Committed.bLoaded = true;
		Committed.bVisible = true;
	}

	for (FName Key : Request.Hide)
	{
		FTerStreamingGoal& Committed = States[Key].CommittedGoal;
		Committed.bLoaded = !Request.Definition->bUnloadHiddenTargets;
		Committed.bVisible = false;
	}

	DestroySource(ActiveAreaSource);
	ActiveAreaSource = Request.Source;
	Request.Source = nullptr;

	for (AActor* Actor : RestorationSources)
	{
		// Baseline sources stay enabled after restoration to keep cells around the respawn coordinates resident.
		// Only the next committed destination takes over that coverage.
		if (IsValid(Actor))
		{
			if (UWorldPartitionStreamingSourceComponent* Source = Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>())
			{
				Source->DisableStreamingSource();
			}
		}
	}
}

void UTerWorldStreamingSubsystem::PollRestoration(double Now)
{
	if (!bRestoring)
	{
		return;
	}

	const bool bSettled = IsSettled();
	if (!bSettled && Now < RestorationDeadline)
	{
		return;
	}

	bRestorationFailed = !bSettled;
	bRestoring = false;
	const FText Error = bRestorationFailed ? FText::FromString(TEXT("World space restoration failed or timed out.")) : FText();
	const FGuid CompletedRestore = RestorationId;
	OnRestorationFinished.Broadcast(CompletedRestore, !bRestorationFailed, Error);
}

void UTerWorldStreamingSubsystem::NotifyFinishedRequests()
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest* Request = Requests.Find(Id);
		if (Request && Request->bNotify && Request->Status != ETerWorldStreamingStatus::Pending)
		{
			Request->bNotify = false;
			const ETerWorldStreamingStatus Status = Request->Status;
			OnRequestFinished.Broadcast(Id, Status);
		}
	}
}

void UTerWorldStreamingSubsystem::StopPollingWhenIdle(double Now)
{
	const bool bWaitingForVolumeResume = Volumes.HasPendingResumeCheck()
		&& GetWorld()->StreamingVolumeUpdateDelay != INDEX_NONE;
	bool bPending = bRestoring || TransitionId.IsValid() || bWaitingForVolumeResume;
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		bPending |= Pair.Value.Status == ETerWorldStreamingStatus::Pending || Pair.Value.bNotify;
	}

	if (bPending)
	{
		return;
	}

	if (IsSettled())
	{
		GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	}
	else if (Now >= SettlementDeadline)
	{
		UE_LOG(LogTer, Warning, TEXT("Streaming cleanup did not settle within its bounded window; pausing polling until the next request or reset."));
		GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	}
}
