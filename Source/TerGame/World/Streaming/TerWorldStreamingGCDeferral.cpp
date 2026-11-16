#include "World/Streaming/TerWorldStreamingGCDeferral.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

namespace TerWorldStreamingGCDeferralPrivate
{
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
		return IsIncrementalReachabilityAnalysisPending()
			|| IsIncrementalUnhashPending()
			|| IsIncrementalPurgePending();
	}
}

FTerStreamingGCDeferral::~FTerStreamingGCDeferral()
{
	// Raw delegate bindings and the process-wide lease must not outlive this object.
	// An idle instance has neither, so the usual destruction touches no engine state.
	if (IsWaiting() || bLeaseHeld)
	{
		End();
	}
}

bool FTerStreamingGCDeferral::IsLeaseHeld() const
{
	return bLeaseHeld;
}

bool FTerStreamingGCDeferral::AcquireLease()
{
	if (bLeaseHeld)
	{
		return true;
	}

	if (!TerWorldStreamingGCDeferralPrivate::AcquireStreamingGCLease())
	{
		return false;
	}

	bLeaseHeld = true;
	return true;
}

bool FTerStreamingGCDeferral::IsWaiting() const
{
	return Phase != EPhase::Idle;
}

void FTerStreamingGCDeferral::BeginWait(const FGuid& InTransitionId, double InDeadline)
{
	if (IsWaiting())
	{
		return;
	}

	TransitionId = InTransitionId;
	Deadline = InDeadline;
	Phase = EPhase::WaitingForIdleCollector;
}

void FTerStreamingGCDeferral::Poll()
{
	if (Phase == EPhase::Idle || Phase == EPhase::Complete || Phase == EPhase::TimedOut)
	{
		return;
	}

	if (Phase == EPhase::CycleComplete && !TerWorldStreamingGCDeferralPrivate::IsGCWorkPending())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCComplete);
		Phase = EPhase::Complete;
		UE_LOG(LogTer, Log, TEXT("Transition deferred GC complete: transition=%s"), *TransitionId.ToString());
		return;
	}

	if (FPlatformTime::Seconds() >= Deadline)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCTimeout);
		UE_LOG(LogTer, Warning, TEXT("Transition deferred GC wait timed out; allowing reveal: transition=%s requested=%d started=%d reachability=%d unhash=%d purge=%d"),
			*TransitionId.ToString(), Phase >= EPhase::Requested, Phase >= EPhase::Started,
			IsIncrementalReachabilityAnalysisPending(), IsIncrementalUnhashPending(), IsIncrementalPurgePending());
		Phase = EPhase::TimedOut;
		return;
	}

	// An already running cycle must finish before we request and observe our new cycle.
	if (Phase == EPhase::WaitingForIdleCollector && GEngine && !TerWorldStreamingGCDeferralPrivate::IsGCWorkPending())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGC);
		StartedHandle = FCoreUObjectDelegates::GetGarbageCollectStartedDelegate().AddRaw(
			this, &FTerStreamingGCDeferral::HandleGarbageCollectionStarted);
		CompleteHandle = FCoreUObjectDelegates::GarbageCollectComplete.AddRaw(
			this, &FTerStreamingGCDeferral::HandleGarbageCollectionComplete);
		Phase = EPhase::Requested;
		UE_LOG(LogTer, Log, TEXT("Transition deferred GC requested (incremental purge): transition=%s"), *TransitionId.ToString());
		GEngine->ForceGarbageCollection(false);
	}
}

bool FTerStreamingGCDeferral::IsReady() const
{
	return Phase == EPhase::Complete || Phase == EPhase::TimedOut;
}

void FTerStreamingGCDeferral::End()
{
	FCoreUObjectDelegates::GetGarbageCollectStartedDelegate().Remove(StartedHandle);
	FCoreUObjectDelegates::GarbageCollectComplete.Remove(CompleteHandle);
	StartedHandle.Reset();
	CompleteHandle.Reset();

	Phase = EPhase::Idle;
	Deadline = 0.0;
	TransitionId.Invalidate();

	if (bLeaseHeld)
	{
		bLeaseHeld = false;
		TerWorldStreamingGCDeferralPrivate::ReleaseStreamingGCLease();
	}
}

void FTerStreamingGCDeferral::HandleGarbageCollectionStarted()
{
	if (Phase == EPhase::Requested)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(TerStreaming_DeferredGCStarted);
		Phase = EPhase::Started;
		UE_LOG(LogTer, Log, TEXT("Transition deferred GC started: transition=%s"), *TransitionId.ToString());
	}
}

void FTerStreamingGCDeferral::HandleGarbageCollectionComplete()
{
	if (Phase == EPhase::Started)
	{
		Phase = EPhase::CycleComplete;
	}
}
