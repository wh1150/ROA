#include "World/Streaming/TerWorldStreamingVolumeControl.h"

#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingVolume.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TerLogChannels.h"

namespace TerWorldStreamingVolumeControlPrivate
{
	struct FVolumeSettings
	{
		bool bInside = false;
		bool bAffectsLoading = false;
		bool bChangeVisibility = false;
		bool bVisible = false;
		bool bBlocking = false;
	};

	void GetViewLocations(UWorld& World, APlayerController* OverridePlayer, const FVector* OverrideLocation, TArray<FVector>& Locations)
	{
		if (World.GetWorldSettings()->bUseClientSideLevelStreamingVolumes != (World.GetNetMode() == NM_Client))
		{
			return;
		}

		for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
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
				|| Volume->StreamingUsage == SVB_LoadingAndVisibility
				|| Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;
			Settings.bVisible |= Volume->StreamingUsage == SVB_LoadingAndVisibility
				|| Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;
			Settings.bBlocking |= Volume->StreamingUsage == SVB_BlockingOnLoad
				|| Volume->StreamingUsage == SVB_VisibilityBlockingOnLoad;

			if (bLog)
			{
				UE_LOG(LogTer, Log, TEXT("Transition volume preload: level=%s volume=%s usage=%d"),
					*Level->GetWorldAssetPackageName(), *Volume->GetName(), static_cast<int32>(Volume->StreamingUsage));
			}
		}

		return Settings;
	}
}

bool FTerStreamingVolumeControl::IsSuspended() const
{
	return Phase != EPhase::Inactive;
}

bool FTerStreamingVolumeControl::HasDestination() const
{
	return Phase >= EPhase::DestinationSet;
}

bool FTerStreamingVolumeControl::IsCommitted() const
{
	return Phase == EPhase::Committed;
}

bool FTerStreamingVolumeControl::HasMovementStarted() const
{
	return bMovementStarted;
}

bool FTerStreamingVolumeControl::HasPendingResumeCheck() const
{
	return !ResumeStates.IsEmpty();
}

bool FTerStreamingVolumeControl::WasSuspensionChangedExternally(const UWorld& World) const
{
	return IsSuspended() && World.StreamingVolumeUpdateDelay != INDEX_NONE;
}

APlayerController* FTerStreamingVolumeControl::GetViewPlayer() const
{
	return ViewPlayer.Get();
}

const FVector& FTerStreamingVolumeControl::GetDestinationViewLocation() const
{
	return DestinationViewLocation;
}

void FTerStreamingVolumeControl::AdvanceTo(EPhase NewPhase)
{
	if (NewPhase > Phase)
	{
		Phase = NewPhase;
	}
}

void FTerStreamingVolumeControl::Suspend(UWorld& World)
{
	PreviousUpdateDelay = World.StreamingVolumeUpdateDelay;
	World.DelayStreamingVolumeUpdates(INDEX_NONE);
	Phase = EPhase::Suspended;

	CaptureStates(World);
}

void FTerStreamingVolumeControl::CaptureStates(UWorld& World)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_CaptureVolumeStates);
	ResumeStates.Reset();

	TArray<FVector> Locations;
	TerWorldStreamingVolumeControlPrivate::GetViewLocations(World, nullptr, nullptr, Locations);
	if (Locations.IsEmpty())
	{
		return;
	}

	for (ULevelStreaming* Level : World.GetStreamingLevels())
	{
		if (!Level || Level->EditorStreamingVolumes.IsEmpty())
		{
			continue;
		}

		const TerWorldStreamingVolumeControlPrivate::FVolumeSettings Settings =
			TerWorldStreamingVolumeControlPrivate::EvaluateVolumes(Level, Locations, false);
		const FTerStreamingGoal Requested = TerWorldStreamingLevelState::GetRequestedGoal(Level);

		FVolumeState State;
		State.Level = Level;
		State.bSourceInside = Settings.bInside;
		State.bAffectsLoading = Settings.bAffectsLoading;
		State.Source = Requested;
		State.bInitialVisible = Requested.bVisible;
		State.bPreloadVisible = State.bInitialVisible && (Settings.bInside || Level->IsLevelLoaded());

		if (Settings.bInside)
		{
			State.Source.bLoaded = true;
			if (Settings.bChangeVisibility)
			{
				State.Source.bVisible = Settings.bVisible;
			}
		}
		else if (Settings.bAffectsLoading)
		{
			State.Source.bLoaded = false;
			State.Source.bVisible = false;
		}

		State.bOriginalBlocking = Level->bShouldBlockOnLoad;
		State.bOriginalBlockOnUnload = Level->bShouldBlockOnUnload;
		State.Target = Requested;

		if (Level->ShouldBeAlwaysLoaded())
		{
			State.Source.bLoaded = true;
			State.Target.bLoaded = true;
			UE_LOG(LogTer, Log, TEXT("Transition volume always loaded (visibility only): level=%s"), *Level->GetWorldAssetPackageName());
		}

		States.Add(TerWorldStreamingLevelState::GetLevelKey(Level), State);
	}
}

bool FTerStreamingVolumeControl::CanSetDestination(const UWorld& World) const
{
	return IsSuspended()
		&& World.StreamingVolumeUpdateDelay == INDEX_NONE
		&& !bRestoring;
}

bool FTerStreamingVolumeControl::SetDestination(
	UWorld& World,
	APlayerController* InViewPlayer,
	const FVector& ViewLocation,
	const AActor* Host,
	FText& Error)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_ResolveDestinationVolumes);

	ViewPlayer = InViewPlayer;
	DestinationViewLocation = ViewLocation;
	AdvanceTo(EPhase::DestinationSet);

	TArray<FVector> Locations;
	TerWorldStreamingVolumeControlPrivate::GetViewLocations(World, InViewPlayer, &ViewLocation, Locations);

	for (TPair<FName, FVolumeState>& Pair : States)
	{
		FVolumeState& State = Pair.Value;
		ULevelStreaming* Level = State.Level.Get();
		if (!Level)
		{
			Error = FText::FromString(TEXT("A transition streaming volume level left the world."));
			return false;
		}

		const TerWorldStreamingVolumeControlPrivate::FVolumeSettings Settings =
			TerWorldStreamingVolumeControlPrivate::EvaluateVolumes(Level, Locations, !State.bDestinationInside);
		State.bDestinationInside = Settings.bInside;
		State.bDestinationVisible = Settings.bChangeVisibility ? Settings.bVisible : State.bInitialVisible;
		State.bDestinationBlocking = Settings.bBlocking;
		State.bTouched |= Settings.bInside;
	}

	UpdateTargets();

	return ValidateHost(Host, Error);
}

bool FTerStreamingVolumeControl::ValidateHost(const AActor* Host, FText& Error) const
{
	for (const TPair<FName, FVolumeState>& Pair : States)
	{
		const FVolumeState& State = Pair.Value;
		const ULevelStreaming* Level = State.Level.Get();

		const bool bLeavesSourceVolume = State.bSourceInside && !State.bDestinationInside && State.bAffectsLoading;
		const bool bHiddenAtDestination = State.bDestinationInside && !State.bDestinationVisible;
		const bool bCurrentlyHidden = State.bTouched && !State.Target.bVisible;
		const bool bWillHide = bLeavesSourceVolume || bHiddenAtDestination || bCurrentlyHidden;

		if (Host && Level && bWillHide && Host->GetLevel() == Level->GetLoadedLevel())
		{
			Error = FText::FromString(FString::Printf(
				TEXT("Transition host cannot be hidden/unloaded by automatic volume control: %s"),
				*Pair.Key.ToString()));
			return false;
		}
	}

	return true;
}

void FTerStreamingVolumeControl::UpdateTargets()
{
	const bool bActivating = Phase >= EPhase::Activating;
	const bool bCommitting = Phase >= EPhase::Committing;

	for (TPair<FName, FVolumeState>& Pair : States)
	{
		FVolumeState& State = Pair.Value;

		if (!bRestoring && State.bDestinationInside)
		{
			State.Target.bLoaded = true;

			// Shared, already visible levels must remain visible while covering the departure region.
			State.Target.bVisible = bActivating ? State.bDestinationVisible : State.bPreloadVisible;
		}
		else if (!bRestoring && bCommitting && State.bSourceInside && State.bAffectsLoading)
		{
			State.bTouched = true;
			State.Target.bLoaded = false;
			State.Target.bVisible = false;
		}
		else if (State.bTouched)
		{
			State.Target = State.Source;
		}

		if (const ULevelStreaming* Level = State.Level.Get())
		{
			State.Target.bLoaded |= Level->ShouldBeAlwaysLoaded();
		}
	}
}

void FTerStreamingVolumeControl::BeginActivation()
{
	AdvanceTo(EPhase::Activating);
	UpdateTargets();
}

void FTerStreamingVolumeControl::BeginCommit()
{
	AdvanceTo(EPhase::Committing);
	UpdateTargets();

	for (const TPair<FName, FVolumeState>& Pair : States)
	{
		const FVolumeState& State = Pair.Value;
		if (!State.bTouched || !State.bSourceInside || State.bDestinationInside || !State.bAffectsLoading)
		{
			continue;
		}

		if (State.Target.bLoaded)
		{
			UE_LOG(LogTer, Log, TEXT("Transition volume commit hide (always loaded): %s"), *Pair.Key.ToString());
		}
		else
		{
			UE_LOG(LogTer, Log, TEXT("Transition volume commit unload: %s"), *Pair.Key.ToString());
		}
	}
}

void FTerStreamingVolumeControl::MarkCommitted()
{
	// Only a commit that this transition began can finish it. A late request of an earlier
	// transition must not push a fresh suspension straight to Committed.
	if (Phase >= EPhase::Committing)
	{
		Phase = EPhase::Committed;
	}
}

void FTerStreamingVolumeControl::SetMovementStarted(bool bStarted)
{
	bMovementStarted = bStarted;
}

void FTerStreamingVolumeControl::Apply(TFunctionRef<void(FName)> OnSourceReleaseIssued)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_ApplyVolumeTargets);

	const bool bCommitting = Phase >= EPhase::Committing;

	for (TPair<FName, FVolumeState>& Pair : States)
	{
		FVolumeState& State = Pair.Value;
		ULevelStreaming* Level = State.Level.Get();
		if (!State.bTouched || !Level)
		{
			continue;
		}

		// Preload/activation are asynchronous. Restore the volume blocking policy only after loading.
		State.bLastBlocking = IsCommitted() && State.bDestinationInside && State.bDestinationBlocking;
		Level->bShouldBlockOnLoad = State.bLastBlocking;
		Level->bShouldBlockOnUnload = false;
		State.bApplied = true;

		const bool bReleasesSource = bCommitting
			&& !bRestoring
			&& State.bSourceInside
			&& !State.bDestinationInside
			&& State.bAffectsLoading
			&& !State.Target.bVisible;
		if (bReleasesSource)
		{
			// Reported before the goal is written, so the owner knows about it even if the commit fails afterwards.
			OnSourceReleaseIssued(Pair.Key);
		}

		Level->SetShouldBeVisible(State.Target.bVisible);
		if (!Level->ShouldBeAlwaysLoaded())
		{
			Level->SetShouldBeLoaded(State.Target.bLoaded);
		}
	}
}

void FTerStreamingVolumeControl::Restore()
{
	if (!IsSuspended() || bMovementStarted)
	{
		return;
	}

	// Restoring outranks every phase in UpdateTargets() and Apply(), so the phase itself is left alone.
	bRestoring = true;
	UpdateTargets();
	Apply([](FName)
	{
	});
}

bool FTerStreamingVolumeControl::End(UWorld& World, bool bResume)
{
	if (!IsSuspended())
	{
		return false;
	}

	for (const TPair<FName, FVolumeState>& Pair : States)
	{
		const FVolumeState& State = Pair.Value;
		ULevelStreaming* Level = State.Level.Get();
		if (!Level)
		{
			continue;
		}

		if (State.bApplied && Level->bShouldBlockOnLoad == State.bLastBlocking)
		{
			Level->bShouldBlockOnLoad = State.bOriginalBlocking;
		}

		if (State.bApplied && !Level->bShouldBlockOnUnload)
		{
			Level->bShouldBlockOnUnload = State.bOriginalBlockOnUnload;
		}

		if (bResume && HasDestination())
		{
			ResumeStates.Add(Level, TerWorldStreamingLevelState::GetRequestedGoal(Level));
		}
	}

	if (World.StreamingVolumeUpdateDelay == INDEX_NONE)
	{
		World.DelayStreamingVolumeUpdates(PreviousUpdateDelay);
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("Streaming volume delay was changed externally; preserving %d instead of restoring %d."),
			World.StreamingVolumeUpdateDelay, PreviousUpdateDelay);
	}

	States.Reset();
	ViewPlayer.Reset();
	Phase = EPhase::Inactive;
	bRestoring = false;
	bMovementStarted = false;

	const bool bResumed = bResume && !World.bIsTearingDown;
	if (bResumed)
	{
		CheckResume(World);
	}
	else
	{
		ResumeStates.Reset();
	}

	return bResumed;
}

void FTerStreamingVolumeControl::CheckResume(UWorld& World)
{
	if (ResumeStates.IsEmpty() || World.StreamingVolumeUpdateDelay != 0 || IsSuspended())
	{
		return;
	}

	// Take the diagnostic snapshot out of this object before engine callbacks can reenter the owner.
	const TMap<TWeakObjectPtr<ULevelStreaming>, FTerStreamingGoal> PreviousStates = MoveTemp(ResumeStates);
	ResumeStates.Reset();
	World.ProcessLevelStreamingVolumes();

	for (const TPair<TWeakObjectPtr<ULevelStreaming>, FTerStreamingGoal>& Pair : PreviousStates)
	{
		const ULevelStreaming* Level = Pair.Key.Get();
		if (!Level)
		{
			continue;
		}

		const FTerStreamingGoal& Previous = Pair.Value;
		const FTerStreamingGoal Current = TerWorldStreamingLevelState::GetRequestedGoal(Level);
		if (Previous != Current)
		{
			UE_LOG(LogTer, Warning, TEXT("Volume resume changed level=%s loaded=%d->%d visible=%d->%d (live viewpoint/volume settings may have changed)."),
				*Level->GetWorldAssetPackageName(), Previous.bLoaded, Current.bLoaded, Previous.bVisible, Current.bVisible);
		}
	}
}

bool FTerStreamingVolumeControl::AreTargetsReady(FText& Error) const
{
	bool bReady = true;
	for (const TPair<FName, FVolumeState>& Pair : States)
	{
		const FVolumeState& State = Pair.Value;
		if (!State.bTouched)
		{
			continue;
		}

		FText LevelError;
		bReady &= TerWorldStreamingLevelState::IsLevelReady(State.Level.Get(), State.Target, LevelError);
		if (!LevelError.IsEmpty())
		{
			Error = FText::FromString(LevelError.ToString() + TEXT(" key=") + Pair.Key.ToString());
		}
	}

	return bReady;
}

void FTerStreamingVolumeControl::AppendBlockedTargets(FString& Details) const
{
	for (const TPair<FName, FVolumeState>& Pair : States)
	{
		const FVolumeState& State = Pair.Value;
		if (!State.bTouched)
		{
			continue;
		}

		FText Error;
		if (!TerWorldStreamingLevelState::IsLevelReady(State.Level.Get(), State.Target, Error))
		{
			Details += TerWorldStreamingLevelState::DescribeLevel(State.Level.Get(), State.Target);
			Details += TEXT(" key=") + Pair.Key.ToString() + TEXT("; ");
		}
	}
}
