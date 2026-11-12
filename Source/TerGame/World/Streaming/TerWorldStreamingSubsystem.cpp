#include "World/Streaming/TerWorldStreamingSubsystem.h"

#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/LevelStreaming.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/LevelStreamingVolume.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameModes/TerGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"

namespace TerWorldStreamingSubsystemPrivate
{
	constexpr double SettlementTimeoutSeconds = 60.0;
	const FName StreamingGCTag(TEXT("TerTransitionGC"));

	struct FStreamingGCOverride
	{
		const TCHAR* Name = nullptr;
		int32 PreviousValue = 0;
		uint32 PreviousPriority = 0;
		bool bTagged = false;

		bool Suspend(const TCHAR* InName)
		{
			Name = InName;
			IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
			if (!Variable)
			{
				return false;
			}
			PreviousValue = Variable->GetInt();
			PreviousPriority = Variable->GetFlags() & ECVF_SetByMask;
			if (PreviousPriority < ECVF_SetByConsole)
			{
				// Own a separate history entry even if the original value is already zero.
				bTagged = true;
				Variable->Set(0, ECVF_SetByTemp, StreamingGCTag);
			}
			UE_LOG(LogTer, Log, TEXT("Streaming GC acquire: %s original=%d priority=0x%08x appliedPriority=0x%08x value=%d tagged=%d"),
				Name, PreviousValue, PreviousPriority, Variable->GetFlags() & ECVF_SetByMask, Variable->GetInt(), bTagged);
			return Variable->GetInt() == 0;
		}

		void Restore()
		{
			IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
			const bool bRemoveTag = bTagged;
			bTagged = false;
			if (bRemoveTag && Variable)
			{
				// Unset only our Temp entry; Console and other tags retain their own history.
				Variable->Unset(ECVF_SetByTemp, StreamingGCTag);
			}
			if (Variable)
			{
				UE_LOG(LogTer, Log, TEXT("Streaming GC release: %s original=%d priority=0x%08x removedPriority=0x%08x restored=%d restoredPriority=0x%08x"),
					Name, PreviousValue, PreviousPriority, bRemoveTag ? uint32(ECVF_SetByTemp) : 0u,
					Variable->GetInt(), Variable->GetFlags() & ECVF_SetByMask);
			}
		}
	};

	// CVars are process-wide: overlapping PIE worlds must not restore another world's override.
	int32 StreamingGCLeaseCount = 0;
	FStreamingGCOverride ForceAfterStreamedOut;
	FStreamingGCOverride ContinuousLevelPurge;

	bool AcquireStreamingGCLease()
	{
		if (StreamingGCLeaseCount > 0)
		{
			++StreamingGCLeaseCount;
			return true;
		}
		const bool bForceSuspended = ForceAfterStreamedOut.Suspend(TEXT("s.ForceGCAfterLevelStreamedOut"));
		const bool bContinuousSuspended = ContinuousLevelPurge.Suspend(TEXT("s.ContinuouslyIncrementalGCWhileLevelsPendingPurge"));
		if (!bForceSuspended || !bContinuousSuspended)
		{
			ForceAfterStreamedOut.Restore();
			ContinuousLevelPurge.Restore();
			return false;
		}
		StreamingGCLeaseCount = 1;
		return true;
	}

	void ReleaseStreamingGCLease()
	{
		check(StreamingGCLeaseCount > 0);
		--StreamingGCLeaseCount;
		if (StreamingGCLeaseCount == 0)
		{
			ForceAfterStreamedOut.Restore();
			ContinuousLevelPurge.Restore();
		}
	}

	bool IsGCWorkPending()
	{
		return IsIncrementalReachabilityAnalysisPending() || IsIncrementalUnhashPending() || IsIncrementalPurgePending();
	}

	FString DescribeLevel(const ULevelStreaming* Level, bool bLoaded, bool bVisible)
	{
		return FString::Printf(TEXT("level=%s target(loaded=%d visible=%d) current(loaded=%d visible=%d pending=%d state=%d requestedLoaded=%d requestedVisible=%d)"),
			Level ? *Level->GetWorldAssetPackageName() : TEXT("<missing>"), bLoaded, bVisible,
			Level && Level->IsLevelLoaded(), Level && Level->IsLevelVisible(), Level && Level->IsStreamingStatePending(),
			Level ? static_cast<int32>(Level->GetLevelStreamingState()) : -1,
			Level && Level->ShouldBeLoaded(), Level && Level->GetShouldBeVisibleFlag());
	}

	struct FVolumeSettings
	{
		bool bInside = false;
		bool bAffectsLoading = false;
		bool bChangeVisibility = false;
		bool bVisible = false;
		bool bBlocking = false;
	};

	void GetViewLocations(UWorld* World, APlayerController* OverridePlayer, const FVector* OverrideLocation, TArray<FVector>& Locations)
	{
		if (World->GetWorldSettings()->bUseClientSideLevelStreamingVolumes != (World->GetNetMode() == NM_Client))
		{
			return;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Player = It->Get();
			if (It->GetResidence() == EResidence::Remote || !Player || !Player->bIsUsingStreamingVolumes)
			{
				continue;
			}
			FVector Location;
			FRotator Rotation;
			Player->GetPlayerViewPoint(Location, Rotation);
			if (Player == OverridePlayer && OverrideLocation)
			{
				Location = *OverrideLocation;
			}
			Locations.Add(Location);
		}
	}

	FVolumeSettings EvaluateVolumes(const ULevelStreaming* Level, const TArray<FVector>& Locations, bool bLog)
	{
		FVolumeSettings Settings;
		// Match the engine's first eligible volume rule for outside-volume unloading.
		bool bFoundEligible = false;
		for (const ALevelStreamingVolume* Volume : Level->EditorStreamingVolumes)
		{
			if (!Volume || Volume->bEditorPreVisOnly || Volume->bDisabled)
			{
				continue;
			}
			if (!bFoundEligible)
			{
				Settings.bAffectsLoading = Volume->StreamingUsage != SVB_BlockingOnLoad;
				bFoundEligible = true;
			}
			bool bInside = false;
			for (const FVector& Location : Locations)
			{
				bInside |= Volume->EncompassesPoint(Location);
			}
			if (!bInside)
			{
				continue;
			}
			Settings.bInside = true;
			Settings.bChangeVisibility |= Volume->StreamingUsage == SVB_LoadingNotVisible
				|| Volume->StreamingUsage == SVB_LoadingAndVisibility || Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;
			Settings.bVisible |= Volume->StreamingUsage == SVB_LoadingAndVisibility || Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;
			Settings.bBlocking |= Volume->StreamingUsage == SVB_BlockingOnLoad || Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;
			if (bLog)
			{
				UE_LOG(LogTer, Log, TEXT("Transition volume preload: level=%s volume=%s usage=%d"),
					*Level->GetWorldAssetPackageName(), *Volume->GetName(), static_cast<int32>(Volume->StreamingUsage));
			}
		}
		return Settings;
	}

	bool IsLevelReady(const ULevelStreaming* Level, bool bLoaded, bool bVisible, FText& Error)
	{
		if (Level && Level->ShouldBeAlwaysLoaded())
		{
			bLoaded = true;
		}
		if (!Level || (bLoaded && Level->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad))
		{
			Error = FText::FromString(TEXT("Streaming target missing or failed to load: ") + DescribeLevel(Level, bLoaded, bVisible));
			return false;
		}
		if (Level->ShouldBeLoaded() != bLoaded)
		{
			Error = FText::FromString(TEXT("Streaming target rejected its loading goal: ") + DescribeLevel(Level, bLoaded, bVisible));
			return false;
		}
		return Level->IsLevelLoaded() == bLoaded && Level->IsLevelVisible() == bVisible && !Level->IsStreamingStatePending();
	}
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
			const FName Key(*UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()));
			InitialLevels.Add(Key, TPair<bool, bool>(Level->ShouldBeLoaded(), Level->GetShouldBeVisibleFlag()));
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
	if (bDeferStreamingGC)
	{
		if (!TerWorldStreamingSubsystemPrivate::AcquireStreamingGCLease())
		{
			return false;
		}
		bStreamingGCLeaseHeld = true;
	}
	TransitionOwner = Owner;
	TransitionId = RequestId;
	PreviousVolumeUpdateDelay = GetWorld()->StreamingVolumeUpdateDelay;
	GetWorld()->DelayStreamingVolumeUpdates(INDEX_NONE);
	bVolumeUpdatesSuspended = true;
	CaptureVolumeStates();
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

void UTerWorldStreamingSubsystem::CaptureVolumeStates()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_CaptureVolumeStates);
	VolumeResumeStates.Reset();
	TArray<FVector> Locations;
	TerWorldStreamingSubsystemPrivate::GetViewLocations(GetWorld(), nullptr, nullptr, Locations);
	if (Locations.IsEmpty())
	{
		return;
	}
	for (ULevelStreaming* Level : GetWorld()->GetStreamingLevels())
	{
		if (!Level || Level->EditorStreamingVolumes.IsEmpty())
		{
			continue;
		}
		const auto Settings = TerWorldStreamingSubsystemPrivate::EvaluateVolumes(Level, Locations, false);
		FVolumeState State;
		State.Level = Level;
		State.bSourceInside = Settings.bInside;
		State.bAffectsLoading = Settings.bAffectsLoading;
		State.bSourceLoaded = Level->ShouldBeLoaded();
		State.bSourceVisible = Level->GetShouldBeVisibleFlag();
		State.bInitialVisible = State.bSourceVisible;
		State.bPreloadVisible = State.bInitialVisible && (Settings.bInside || Level->IsLevelLoaded());
		if (Settings.bInside)
		{
			State.bSourceLoaded = true;
			if (Settings.bChangeVisibility)
			{
				State.bSourceVisible = Settings.bVisible;
			}
		}
		else if (Settings.bAffectsLoading)
		{
			State.bSourceLoaded = false;
			State.bSourceVisible = false;
		}
		State.bOriginalBlocking = Level->bShouldBlockOnLoad;
		State.bOriginalBlockOnUnload = Level->bShouldBlockOnUnload;
		State.bLoaded = Level->ShouldBeLoaded();
		State.bVisible = Level->GetShouldBeVisibleFlag();
		if (Level->ShouldBeAlwaysLoaded())
		{
			State.bSourceLoaded = true;
			State.bLoaded = true;
			UE_LOG(LogTer, Log, TEXT("Transition volume always loaded (visibility only): level=%s"), *Level->GetWorldAssetPackageName());
		}
		VolumeStates.Add(FName(*UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName())), State);
	}
}

bool UTerWorldStreamingSubsystem::SetTransitionDestination(
	UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, FText& Error)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_ResolveDestinationVolumes);
	if (!bVolumeUpdatesSuspended || TransitionOwner != Owner || !IsValid(ViewPlayer)
		|| ViewPlayer->GetWorld() != GetWorld() || ViewLocation.ContainsNaN()
		|| GetWorld()->StreamingVolumeUpdateDelay != INDEX_NONE || bVolumeRestoring)
	{
		Error = FText::FromString(TEXT("Destination volume lookup requires a valid viewpoint and the current suspended transition."));
		return false;
	}
	if (!bStreamingGCLeaseHeld)
	{
		if (!TerWorldStreamingSubsystemPrivate::AcquireStreamingGCLease())
		{
			Error = FText::FromString(TEXT("Could not suspend per-level streaming GC for the transition."));
			return false;
		}
		bStreamingGCLeaseHeld = true;
	}
	VolumePlayer = ViewPlayer;
	DestinationViewLocation = ViewLocation;
	bVolumeDestinationSet = true;
	TArray<FVector> Locations;
	TerWorldStreamingSubsystemPrivate::GetViewLocations(GetWorld(), ViewPlayer, &ViewLocation, Locations);
	for (TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		FVolumeState& State = Pair.Value;
		ULevelStreaming* Level = State.Level.Get();
		if (!Level)
		{
			Error = FText::FromString(TEXT("A transition streaming volume level left the world."));
			RestoreVolumeTargets();
			return false;
		}
		const auto Settings = TerWorldStreamingSubsystemPrivate::EvaluateVolumes(Level, Locations, !State.bDestinationInside);
		State.bDestinationInside = Settings.bInside;
		State.bDestinationVisible = Settings.bChangeVisibility ? Settings.bVisible : State.bInitialVisible;
		State.bDestinationBlocking = Settings.bBlocking;
		State.bTouched |= Settings.bInside;
	}
	UpdateVolumeTargets();
	if (!ValidateVolumeHost(Error))
	{
		RestoreVolumeTargets();
		return false;
	}
	return true;
}

bool UTerWorldStreamingSubsystem::ValidateVolumeHost(FText& Error) const
{
	const UActorComponent* Component = Cast<UActorComponent>(TransitionOwner.Get());
	const AActor* Host = Component ? Component->GetOwner() : Cast<AActor>(TransitionOwner.Get());
	for (const TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		const FVolumeState& State = Pair.Value;
		const ULevelStreaming* Level = State.Level.Get();
		const bool bWillHide = (State.bSourceInside && !State.bDestinationInside && State.bAffectsLoading)
			|| (State.bDestinationInside && !State.bDestinationVisible) || (State.bTouched && !State.bVisible);
		if (Host && Level && bWillHide && Host->GetLevel() == Level->GetLoadedLevel())
		{
			Error = FText::FromString(FString::Printf(TEXT("Transition host cannot be hidden/unloaded by automatic volume control: %s"), *Pair.Key.ToString()));
			return false;
		}
	}
	return true;
}

void UTerWorldStreamingSubsystem::UpdateVolumeTargets()
{
	for (TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		FVolumeState& State = Pair.Value;
		if (!bVolumeRestoring && State.bDestinationInside)
		{
			State.bLoaded = true;
			// Shared, already visible levels must remain visible while covering the departure region.
			State.bVisible = bVolumeActivation ? State.bDestinationVisible : State.bPreloadVisible;
		}
		else if (!bVolumeRestoring && bVolumeCommit && State.bSourceInside && State.bAffectsLoading)
		{
			State.bTouched = true;
			State.bLoaded = false;
			State.bVisible = false;
		}
		else if (State.bTouched)
		{
			State.bLoaded = State.bSourceLoaded;
			State.bVisible = State.bSourceVisible;
		}
		if (const ULevelStreaming* Level = State.Level.Get())
		{
			State.bLoaded |= Level->ShouldBeAlwaysLoaded();
		}
	}
}

void UTerWorldStreamingSubsystem::ApplyVolumeTargets()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_ApplyVolumeTargets);
	for (TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		FVolumeState& State = Pair.Value;
		ULevelStreaming* Level = State.Level.Get();
		if (!State.bTouched || !Level)
		{
			continue;
		}
		// Preload/activation are asynchronous. Restore the volume blocking policy only after loading.
		State.bLastBlocking = bVolumesCommitted && State.bDestinationInside && State.bDestinationBlocking;
		Level->bShouldBlockOnLoad = State.bLastBlocking;
		Level->bShouldBlockOnUnload = false;
		State.bApplied = true;
		if (bVolumeCommit && !bVolumeRestoring && State.bSourceInside && !State.bDestinationInside
			&& State.bAffectsLoading && !State.bVisible)
		{
			for (TPair<FGuid, FTerWorldStreamingRequest>& RequestPair : Requests)
			{
				FTerWorldStreamingRequest& Request = RequestPair.Value;
				// A commit that failed on its deadline in this Poll still issues the unload below (movement keeps
				// bVolumeCommit), so it must be recorded before the end-of-Poll failure notification.
				if (Request.bCommit && Request.bUsesVolumes && Request.VolumeTransitionId == TransitionId
					&& (Request.Status == ETerWorldStreamingStatus::Pending || Request.Status == ETerWorldStreamingStatus::Failed))
				{
					Request.bSourceReleaseStarted = true;
					Request.SourceReleaseLevel = Pair.Key;
				}
			}
		}
		Level->SetShouldBeVisible(State.bVisible);
		if (!Level->ShouldBeAlwaysLoaded())
		{
			Level->SetShouldBeLoaded(State.bLoaded);
		}
	}
}

bool UTerWorldStreamingSubsystem::AreVolumesReady(FText& Error) const
{
	bool bReady = true;
	for (const TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		const FVolumeState& State = Pair.Value;
		if (State.bTouched)
		{
			FText LevelError;
			bReady &= TerWorldStreamingSubsystemPrivate::IsLevelReady(State.Level.Get(), State.bLoaded, State.bVisible, LevelError);
			if (!LevelError.IsEmpty())
			{
				Error = FText::FromString(LevelError.ToString() + TEXT(" key=") + Pair.Key.ToString());
			}
		}
	}
	return bReady;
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
	if (!SetTransitionDestination(Request->Owner.Get(), VolumePlayer.Get(), ViewLocation, Error))
	{
		return false;
	}
	ApplyVolumeTargets();
	if (AreVolumesReady(Error))
	{
		return true;
	}
	if (Error.IsEmpty())
	{
		Request->Status = ETerWorldStreamingStatus::Pending;
		Request->bNotify = false;
		Request->EarliestFrame = GFrameCounter + 2;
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
	if (TransitionOwner == Owner && TransitionId == RequestId && bVolumeDestinationSet)
	{
		bTransitionMovementStarted = true;
	}
}

void UTerWorldStreamingSubsystem::RestoreTransitionSource(UObject* Owner, FGuid RequestId)
{
	if (TransitionOwner == Owner && TransitionId == RequestId && !bVolumesCommitted)
	{
		bTransitionMovementStarted = false;
		EndDeferredGC();
		RestoreVolumeTargets();
		Wake();
	}
}

bool UTerWorldStreamingSubsystem::RequestTransitionGarbageCollection(FGuid RequestId, double Deadline)
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request || !Request->bUsesVolumes || Request->VolumeTransitionId != TransitionId
		|| Request->Status != ETerWorldStreamingStatus::Completed || !bStreamingGCLeaseHeld)
	{
		return false;
	}
	if (!bDeferredGCWaiting)
	{
		bDeferredGCWaiting = true;
		DeferredGCDeadline = Deadline;
		Wake();
		PollDeferredGC();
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
	if (!bStreamingGCLeaseHeld)
	{
		// External volume control interruption already released our GC scope.
		return true;
	}
	PollDeferredGC();
	return bDeferredGCComplete;
}

void UTerWorldStreamingSubsystem::HandleGarbageCollectionStarted()
{
	if (bDeferredGCRequested && !bDeferredGCStarted)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCStarted);
		bDeferredGCStarted = true;
		UE_LOG(LogTer, Log, TEXT("Transition deferred GC started: transition=%s"), *TransitionId.ToString());
	}
}

void UTerWorldStreamingSubsystem::HandleGarbageCollectionComplete()
{
	if (bDeferredGCStarted)
	{
		bDeferredGCCycleComplete = true;
	}
}

void UTerWorldStreamingSubsystem::PollDeferredGC()
{
	if (!bDeferredGCWaiting || bDeferredGCTimedOut)
	{
		return;
	}
	if (bDeferredGCCycleComplete && !TerWorldStreamingSubsystemPrivate::IsGCWorkPending())
	{
		if (!bDeferredGCComplete)
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCComplete);
			bDeferredGCComplete = true;
			UE_LOG(LogTer, Log, TEXT("Transition deferred GC complete: transition=%s"), *TransitionId.ToString());
		}
		return;
	}
	bDeferredGCComplete = false;
	if (FPlatformTime::Seconds() >= DeferredGCDeadline)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCTimeout);
		UE_LOG(LogTer, Warning, TEXT("Transition deferred GC wait timed out; allowing reveal: transition=%s requested=%d started=%d reachability=%d unhash=%d purge=%d"),
			*TransitionId.ToString(), bDeferredGCRequested, bDeferredGCStarted,
			IsIncrementalReachabilityAnalysisPending(), IsIncrementalUnhashPending(), IsIncrementalPurgePending());
		bDeferredGCComplete = true;
		bDeferredGCTimedOut = true;
		return;
	}
	// An already running cycle must finish before we request and observe our new cycle.
	if (!bDeferredGCRequested && GEngine && !TerWorldStreamingSubsystemPrivate::IsGCWorkPending())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGC);
		GCStartedHandle = FCoreUObjectDelegates::GetGarbageCollectStartedDelegate().AddUObject(this, &ThisClass::HandleGarbageCollectionStarted);
		GCCompleteHandle = FCoreUObjectDelegates::GarbageCollectComplete.AddUObject(this, &ThisClass::HandleGarbageCollectionComplete);
		bDeferredGCRequested = true;
		UE_LOG(LogTer, Log, TEXT("Transition deferred GC requested (incremental purge): transition=%s"), *TransitionId.ToString());
		GEngine->ForceGarbageCollection(false);
	}
}

void UTerWorldStreamingSubsystem::EndDeferredGC()
{
	FCoreUObjectDelegates::GetGarbageCollectStartedDelegate().Remove(GCStartedHandle);
	FCoreUObjectDelegates::GarbageCollectComplete.Remove(GCCompleteHandle);
	GCStartedHandle.Reset();
	GCCompleteHandle.Reset();
	bDeferredGCWaiting = false;
	bDeferredGCRequested = false;
	bDeferredGCStarted = false;
	bDeferredGCCycleComplete = false;
	bDeferredGCComplete = false;
	bDeferredGCTimedOut = false;
	if (bStreamingGCLeaseHeld)
	{
		bStreamingGCLeaseHeld = false;
		TerWorldStreamingSubsystemPrivate::ReleaseStreamingGCLease();
	}
}

void UTerWorldStreamingSubsystem::RestoreVolumeTargets()
{
	if (!bVolumeUpdatesSuspended || bRestoring || bTransitionMovementStarted)
	{
		return;
	}
	bVolumeRestoring = true;
	bVolumeCommit = false;
	UpdateVolumeTargets();
	ApplyVolumeTargets();
}

void UTerWorldStreamingSubsystem::EndVolumeControl(bool bResume)
{
	EndDeferredGC();
	if (!bVolumeUpdatesSuspended)
	{
		return;
	}
	UWorld* World = GetWorld();
	for (const TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		const FVolumeState& State = Pair.Value;
		if (ULevelStreaming* Level = State.Level.Get())
		{
			if (State.bApplied && Level->bShouldBlockOnLoad == State.bLastBlocking)
			{
				Level->bShouldBlockOnLoad = State.bOriginalBlocking;
			}
			if (State.bApplied && !Level->bShouldBlockOnUnload)
			{
				Level->bShouldBlockOnUnload = State.bOriginalBlockOnUnload;
			}
			if (bResume && bVolumeDestinationSet)
			{
				VolumeResumeStates.Add(Level, TPair<bool, bool>(Level->ShouldBeLoaded(), Level->GetShouldBeVisibleFlag()));
			}
		}
	}
	if (World->StreamingVolumeUpdateDelay == INDEX_NONE)
	{
		World->DelayStreamingVolumeUpdates(PreviousVolumeUpdateDelay);
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("Streaming volume delay was changed externally; preserving %d instead of restoring %d."),
			World->StreamingVolumeUpdateDelay, PreviousVolumeUpdateDelay);
	}
	VolumeStates.Reset();
	VolumePlayer.Reset();
	bVolumeUpdatesSuspended = false;
	bVolumeDestinationSet = false;
	bVolumeActivation = false;
	bVolumeCommit = false;
	bVolumesCommitted = false;
	bVolumeRestoring = false;
	bTransitionMovementStarted = false;
	if (bResume && !World->bIsTearingDown)
	{
		CheckVolumeResume();
		Wake();
	}
	else
	{
		VolumeResumeStates.Reset();
	}
}

void UTerWorldStreamingSubsystem::CheckVolumeResume()
{
	if (VolumeResumeStates.IsEmpty() || GetWorld()->StreamingVolumeUpdateDelay != 0 || bVolumeUpdatesSuspended)
	{
		return;
	}
	// Take the diagnostic snapshot out of subsystem state before engine callbacks can reenter us.
	TMap<TWeakObjectPtr<ULevelStreaming>, TPair<bool, bool>> PreviousStates = MoveTemp(VolumeResumeStates);
	GetWorld()->ProcessLevelStreamingVolumes();
	for (const auto& Pair : PreviousStates)
	{
		if (const ULevelStreaming* Level = Pair.Key.Get())
		{
			if (Pair.Value.Key != Level->ShouldBeLoaded() || Pair.Value.Value != Level->GetShouldBeVisibleFlag())
			{
				UE_LOG(LogTer, Warning, TEXT("Volume resume changed level=%s loaded=%d->%d visible=%d->%d (live viewpoint/volume settings may have changed)."),
					*Level->GetWorldAssetPackageName(), Pair.Value.Key, Level->ShouldBeLoaded(), Pair.Value.Value, Level->GetShouldBeVisibleFlag());
			}
		}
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
	Request.bUsesVolumes = Owner == TransitionOwner && bVolumeDestinationSet;
	Request.VolumeTransitionId = TransitionId;
	if (!IsValid(Owner) || Owner->GetWorld() != GetWorld() || !FlowId.IsValid() || !IsValid(Definition)
		|| GetWorld()->GetNetMode() == NM_Client || bEnding || bRestoring || bRestorationFailed
		|| (bActivation && TransitionOwner != Owner)
		|| !FMath::IsFinite(Definition->LoadTimeout) || Definition->LoadTimeout <= 0.0f
		|| !FMath::IsFinite(Definition->ActivationTimeout) || Definition->ActivationTimeout <= 0.0f
		|| ((Definition->Mode == ETerWorldStreamingMode::WorldPartition) != GetWorld()->IsPartitionedWorld()))
	{
		FailRequest(Id, FText::FromString(TEXT("Invalid streaming owner, definition, world mode, deadline or transition ownership.")));
		return Id;
	}
	Request.Deadline = FPlatformTime::Seconds() + Definition->LoadTimeout;
	if (Request.bUsesVolumes && bActivation)
	{
		bVolumeActivation = true;
		UpdateVolumeTargets();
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

bool UTerWorldStreamingSubsystem::RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error)
{
	const FString Package = Target.ToSoftObjectPath().GetLongPackageName();
	Key = FName(*Package);
	ULevelStreaming* Found = nullptr;
	for (ULevelStreaming* Level : GetWorld()->GetStreamingLevels())
	{
		if (Level && UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()) == Package)
		{
			Found = Level;
			break;
		}
	}
	const ATerGameMode* GameMode = GetWorld()->GetAuthGameMode<ATerGameMode>();
	const bool bStartup = GameMode && GameMode->IsRequiredStartupLevel(Key);
	if (!Found || !InitialLevels.Contains(Key) || !Found->EditorStreamingVolumes.IsEmpty()
		|| (bHiding && (bStartup || Found->IsA<ULevelStreamingAlwaysLoaded>())))
	{
		Error = FText::FromString(FString::Printf(TEXT("Level '%s' is missing, volume-controlled, or mandatory startup terrain cannot be hidden."), *Package));
		return false;
	}
	if (!States.Contains(Key))
	{
		FTerWorldStreamingState State;
		State.Level = Found;
		State.bDefaultLoaded = bStartup || InitialLevels[Key].Key;
		State.bDefaultVisible = bStartup || InitialLevels[Key].Value;
		State.bLoaded = Found->ShouldBeLoaded();
		State.bVisible = Found->GetShouldBeVisibleFlag();
		States.Add(Key, State);
	}
	return true;
}

bool UTerWorldStreamingSubsystem::ValidateTransitionHost(
	UObject* RequestOwner, const UTerWorldStreamingDefinition* Definition, FText& Error) const
{
	const UActorComponent* Component = Cast<UActorComponent>(RequestOwner);
	const AActor* HostActor = Component ? Component->GetOwner() : Cast<AActor>(RequestOwner);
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
		State.bDefaultLoaded = Instance->GetInitialRuntimeState() != EDataLayerRuntimeState::Unloaded;
		State.bDefaultVisible = Instance->GetInitialRuntimeState() == EDataLayerRuntimeState::Activated;
		State.bLoaded = Instance->GetRuntimeState() != EDataLayerRuntimeState::Unloaded;
		State.bVisible = Instance->GetRuntimeState() == EDataLayerRuntimeState::Activated;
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
		if (Request.bActivation && !RestorationDefinitions.Contains(DefinitionPath))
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
	Request.EarliestFrame = GFrameCounter + 2;
	if (Request.bActivation)
	{
		Request.Deadline = FPlatformTime::Seconds() + Definition->ActivationTimeout;
	}
	if (Request.HardDeadline > 0.0)
	{
		Request.Deadline = FMath::Min(Request.Deadline, Request.HardDeadline);
	}
	return true;
}

void UTerWorldStreamingSubsystem::GetDesiredState(FName Key, bool& bLoaded, bool& bVisible) const
{
	const FTerWorldStreamingState& State = States.FindChecked(Key);
	bLoaded = State.bLoaded;
	bVisible = State.bVisible;
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		if (!Request.bResolved || !Request.Owner.IsValid()
			|| (Request.Status != ETerWorldStreamingStatus::Pending && Request.Status != ETerWorldStreamingStatus::Ready))
		{
			continue;
		}
		if (Request.Show.Contains(Key))
		{
			bLoaded = true;
			bVisible |= Request.bActivation;
		}
	}
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		if (Request.bCommit && Request.bResolved && Request.Owner.IsValid()
			&& Request.Status == ETerWorldStreamingStatus::Pending && Request.Hide.Contains(Key))
		{
			bLoaded = !Request.Definition->bUnloadHiddenTargets;
			bVisible = false;
		}
	}
}

void UTerWorldStreamingSubsystem::ApplyTargets()
{
	ApplyVolumeTargets();
	for (TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		bool bLoaded;
		bool bVisible;
		GetDesiredState(Pair.Key, bLoaded, bVisible);
		if (ULevelStreaming* Level = Pair.Value.Level.Get())
		{
			Level->bShouldBlockOnLoad = false;
			Level->bShouldBlockOnUnload = false;
			RecordAppliedLevelTarget(Pair.Key, bLoaded, bVisible);
			Level->SetShouldBeVisible(bVisible);
			Level->SetShouldBeLoaded(bLoaded);
		}
		else if (UDataLayerManager* Manager = GetWorld()->GetDataLayerManager())
		{
			EDataLayerRuntimeState Desired = EDataLayerRuntimeState::Unloaded;
			if (bVisible)
			{
				Desired = EDataLayerRuntimeState::Activated;
			}
			else if (bLoaded)
			{
				Desired = EDataLayerRuntimeState::Loaded;
			}
			const UDataLayerInstance* Layer = Manager->GetDataLayerInstanceFromAsset(Pair.Value.DataLayer);
			if (Layer && Layer->GetRuntimeState() != Desired)
			{
				Manager->SetDataLayerInstanceRuntimeState(Layer, Desired);
			}
		}
	}
}

void UTerWorldStreamingSubsystem::RecordAppliedLevelTarget(FName Key, bool bLoaded, bool bVisible)
{
	for (TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		FTerWorldStreamingRequest& Request = Pair.Value;
		if (!Request.bActivation || Request.Owner != TransitionOwner
			|| (Request.Status != ETerWorldStreamingStatus::Pending && Request.Status != ETerWorldStreamingStatus::Ready))
		{
			continue;
		}
		if (Request.Show.Contains(Key) || (Request.bCommit && Request.Hide.Contains(Key)))
		{
			Request.AppliedLevelTargets.Add(Key, TPair<bool, bool>(bLoaded, bVisible));
			if (Request.bCommit && Request.Hide.Contains(Key) && !bVisible)
			{
				Request.bSourceReleaseStarted = true;
				Request.SourceReleaseLevel = Key;
			}
		}
	}
}

void UTerWorldStreamingSubsystem::PreserveAppliedTransitionTargets(const FTerWorldStreamingRequest& Request)
{
	if (!Request.bSourceReleaseStarted || !bTransitionMovementStarted || bRestoring
		|| Request.VolumeTransitionId != TransitionId || Request.Owner != TransitionOwner)
	{
		return;
	}
	// Failed requests stop contributing before the receiver is notified. Keep the applied arrival
	// and departure goals now so the next poll cannot apply the original source snapshot.
	for (const TPair<FName, TPair<bool, bool>>& Pair : Request.AppliedLevelTargets)
	{
		if (FTerWorldStreamingState* State = States.Find(Pair.Key))
		{
			State->bLoaded = Pair.Value.Key;
			State->bVisible = Pair.Value.Value;
		}
	}
}

bool UTerWorldStreamingSubsystem::IsTargetReady(FName Key, bool bLoaded, bool bVisible, FText& Error) const
{
	const FTerWorldStreamingState& State = States.FindChecked(Key);
	if (ULevelStreaming* Level = State.Level.Get())
	{
		return TerWorldStreamingSubsystemPrivate::IsLevelReady(Level, bLoaded, bVisible, Error);
	}
	UDataLayerManager* Manager = GetWorld()->GetDataLayerManager();
	const UDataLayerInstance* Layer = Manager ? Manager->GetDataLayerInstanceFromAsset(State.DataLayer) : nullptr;
	EDataLayerRuntimeState Desired = EDataLayerRuntimeState::Unloaded;
	if (bVisible)
	{
		Desired = EDataLayerRuntimeState::Activated;
	}
	else if (bLoaded)
	{
		Desired = EDataLayerRuntimeState::Loaded;
	}
	if (!Layer)
	{
		Error = FText::FromString(TEXT("Streaming target left the world."));
		return false;
	}
	return Layer->GetRuntimeState() == Desired && Layer->GetEffectiveRuntimeState() == Desired;
}

bool UTerWorldStreamingSubsystem::IsSettled() const
{
	FText VolumeError;
	if (!AreVolumesReady(VolumeError))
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
		bool bLoaded;
		bool bVisible;
		GetDesiredState(Pair.Key, bLoaded, bVisible);
		FText Error;
		if (!IsTargetReady(Pair.Key, bLoaded, bVisible, Error))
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
		if (VolumePlayer.IsValid())
		{
			FRotator Rotation;
			VolumePlayer->GetPlayerViewPoint(DestinationViewLocation, Rotation);
		}
		FText Error;
		if (!SetTransitionDestination(TransitionOwner.Get(), VolumePlayer.Get(), DestinationViewLocation, Error)
			|| !AreVolumesReady(Error))
		{
			return false;
		}
		bVolumeCommit = true;
		UpdateVolumeTargets();
		for (const TPair<FName, FVolumeState>& Pair : VolumeStates)
		{
			if (Pair.Value.bTouched && Pair.Value.bSourceInside && !Pair.Value.bDestinationInside && Pair.Value.bAffectsLoading)
			{
				if (Pair.Value.bLoaded)
				{
					UE_LOG(LogTer, Log, TEXT("Transition volume commit hide (always loaded): %s"), *Pair.Key.ToString());
				}
				else
				{
					UE_LOG(LogTer, Log, TEXT("Transition volume commit unload: %s"), *Pair.Key.ToString());
				}
			}
		}
	}
	Request->bCommit = true;
	Request->EarliestFrame = GFrameCounter + 2;
	Request->Status = ETerWorldStreamingStatus::Pending;
	Request->bNotify = false;
	Request->Deadline = FPlatformTime::Seconds() + Request->Definition->ActivationTimeout;
	if (Request->HardDeadline > 0.0)
	{
		Request->Deadline = FMath::Min(Request->Deadline, Request->HardDeadline);
	}
	Wake();
	return true;
}

FText UTerWorldStreamingSubsystem::DescribeBlockedTargets(const FTerWorldStreamingRequest& Request) const
{
	FString Details;
	for (const TPair<FName, FVolumeState>& Pair : VolumeStates)
	{
		const FVolumeState& State = Pair.Value;
		if (!Request.bUsesVolumes || Request.VolumeTransitionId != TransitionId || !State.bTouched)
		{
			continue;
		}
		FText Error;
		if (!TerWorldStreamingSubsystemPrivate::IsLevelReady(State.Level.Get(), State.bLoaded, State.bVisible, Error))
		{
			Details += TerWorldStreamingSubsystemPrivate::DescribeLevel(State.Level.Get(), State.bLoaded, State.bVisible);
			Details += TEXT(" key=") + Pair.Key.ToString() + TEXT("; ");
		}
	}
	for (int32 Group = 0; Group < 2; ++Group)
	{
		if (Group == 1 && !Request.bCommit)
		{
			continue;
		}
		for (FName Key : Group == 0 ? Request.Show : Request.Hide)
		{
			const FTerWorldStreamingState& State = States.FindChecked(Key);
			const bool bLoaded = Group == 0 || !Request.Definition->bUnloadHiddenTargets;
			const bool bVisible = Group == 0 && (Request.bActivation || State.bVisible);
			FText Error;
			if (!IsTargetReady(Key, bLoaded, bVisible, Error))
			{
				if (State.Level.IsValid())
				{
					Details += TerWorldStreamingSubsystemPrivate::DescribeLevel(State.Level.Get(), bLoaded, bVisible);
				}
				else
				{
					Details += FString::Printf(TEXT("target=%s loaded=%d visible=%d (DataLayer missing or not ready)"), *Key.ToString(), bLoaded, bVisible);
				}
				Details += TEXT("; ");
			}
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
	if (Request->bUsesVolumes && Request->VolumeTransitionId == TransitionId)
	{
		EndDeferredGC();
		if (!bVolumesCommitted && !bTransitionMovementStarted)
		{
			RestoreVolumeTargets();
		}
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
	if (Requests.RemoveAndCopyValue(RequestId, Request))
	{
		if (Request.bUsesVolumes && Request.VolumeTransitionId == TransitionId)
		{
			EndDeferredGC();
			if (!bVolumesCommitted && !bTransitionMovementStarted)
			{
				RestoreVolumeTargets();
			}
		}
		if (Request.AssetLoad)
		{
			Request.AssetLoad->CancelHandle();
		}
		DestroySource(Request.Source);
		Wake();
	}
}

void UTerWorldStreamingSubsystem::ReleaseFlow(UObject* Owner, FGuid FlowId)
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (Requests.FindChecked(Id).Owner == Owner && Requests.FindChecked(Id).FlowId == FlowId
			&& !Requests.FindChecked(Id).bActivation)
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
	RestorationEarliestFrame = GFrameCounter + 2;
	bRestorationFailed = false;
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		CancelRequest(Id);
	}
	TransitionOwner.Reset();
	TransitionId.Invalidate();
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
		Pair.Value.bLoaded = Pair.Value.bDefaultLoaded;
		Pair.Value.bVisible = Pair.Value.bDefaultVisible;
	}
	RestorationDeadline = FPlatformTime::Seconds() + 60.0;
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
		GetWorld()->GetTimerManager().SetTimer(PollTimer, this, &ThisClass::Poll, 0.05f, true);
	}
}

void UTerWorldStreamingSubsystem::Poll()
{
	if (bEnding || GetWorld()->bIsTearingDown)
	{
		return;
	}
	CheckVolumeResume();
	PollDeferredGC();
	if (bVolumeUpdatesSuspended && GetWorld()->StreamingVolumeUpdateDelay != INDEX_NONE)
	{
		TArray<FGuid> InterruptedIds;
		Requests.GetKeys(InterruptedIds);
		for (FGuid Id : InterruptedIds)
		{
			const FTerWorldStreamingRequest* Request = Requests.Find(Id);
			if (Request && Request->bUsesVolumes && Request->VolumeTransitionId == TransitionId
				&& (Request->Status == ETerWorldStreamingStatus::Pending || Request->Status == ETerWorldStreamingStatus::Ready))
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
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	const double Now = FPlatformTime::Seconds();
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
		if (!Request.bResolved && (!Request.AssetLoad || Request.AssetLoad->HasLoadCompleted()))
		{
			FText Error;
			if (!ResolveTargets(Request, Error))
			{
				FailRequest(Id, Error);
			}
		}
	}
	ApplyTargets();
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
			const bool bVisible = Request.bActivation || States.FindChecked(Key).bVisible;
			bReady &= IsTargetReady(Key, true, bVisible, Error);
		}
		if (Request.bCommit)
		{
			for (FName Key : Request.Hide)
			{
				bReady &= IsTargetReady(Key, !Request.Definition->bUnloadHiddenTargets, false, Error);
			}
		}
		if (Request.Source)
		{
			const UWorldPartitionStreamingSourceComponent* Source = Request.Source->FindComponentByClass<UWorldPartitionStreamingSourceComponent>();
			bReady &= Source && Source->IsStreamingCompleted();
		}
		if (Request.bUsesVolumes)
		{
			bReady &= AreVolumesReady(Error);
		}
		if (!Error.IsEmpty())
		{
			FailRequest(Id, Error);
		}
		else if (bReady)
		{
			Request.Status = Request.bCommit ? ETerWorldStreamingStatus::Completed : ETerWorldStreamingStatus::Ready;
			Request.bNotify = true;
			Wake();
			if (Request.bCommit)
			{
				bVolumesCommitted |= Request.bUsesVolumes;
				for (FName Key : Request.Show)
				{
					States[Key].bLoaded = true;
					States[Key].bVisible = true;
				}
				for (FName Key : Request.Hide)
				{
					States[Key].bLoaded = !Request.Definition->bUnloadHiddenTargets;
					States[Key].bVisible = false;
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
		}
	}
	if (bRestoring && (IsSettled() || Now >= RestorationDeadline))
	{
		bRestorationFailed = !IsSettled();
		bRestoring = false;
		const FText Error = bRestorationFailed ? FText::FromString(TEXT("World space restoration failed or timed out.")) : FText();
		const FGuid CompletedRestore = RestorationId;
		OnRestorationFinished.Broadcast(CompletedRestore, !bRestorationFailed, Error);
	}
	// State is committed before callbacks; callbacks may release flows or create requests.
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
	bool bPending = bRestoring || TransitionId.IsValid()
		|| (!VolumeResumeStates.IsEmpty() && GetWorld()->StreamingVolumeUpdateDelay != INDEX_NONE);
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		bPending |= Pair.Value.Status == ETerWorldStreamingStatus::Pending || Pair.Value.bNotify;
	}
	if (!bPending)
	{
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
}
