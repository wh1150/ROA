#pragma once

#include "CoreMinimal.h"

/**
 * Streaming GC control of one area transition.
 *
 * While the lease is held, the engine does not collect garbage for each level that streams out.
 * After the transition commits, one collection is requested and observed so the reveal can wait for it.
 *
 * Owned by value by UTerWorldStreamingSubsystem. It binds raw GC delegates, so it must not be copied.
 * The owner calls End() when the transition ends; the destructor only covers an owner that never did.
 */
class TERGAME_API FTerStreamingGCDeferral
{
public:
	FTerStreamingGCDeferral() = default;
	~FTerStreamingGCDeferral();
	FTerStreamingGCDeferral(const FTerStreamingGCDeferral&) = delete;
	FTerStreamingGCDeferral& operator=(const FTerStreamingGCDeferral&) = delete;

	bool IsLeaseHeld() const;

	/** Suspends per-level streaming GC for the whole process. Returns true if this instance already holds the lease. */
	bool AcquireLease();

	bool IsWaiting() const;

	/** Starts waiting for one collection. Deadline is in FPlatformTime::Seconds(). */
	void BeginWait(const FGuid& InTransitionId, double InDeadline);

	/** Advances the wait: requests the collection once the collector is idle, then observes it. */
	void Poll();

	/** True once the requested collection finished or the deadline passed. Stays true until End(). */
	bool IsReady() const;

	/** Unbinds GC delegates, forgets the wait and releases the lease. Safe to call repeatedly. */
	void End();

private:
	/** Strictly forward. Complete and TimedOut are final until End(). */
	enum class EPhase : uint8
	{
		Idle,
		WaitingForIdleCollector,
		Requested,
		Started,
		CycleComplete,
		Complete,
		TimedOut
	};

	void HandleGarbageCollectionStarted();
	void HandleGarbageCollectionComplete();

	EPhase Phase = EPhase::Idle;
	bool bLeaseHeld = false;
	double Deadline = 0.0;
	FGuid TransitionId;
	FDelegateHandle StartedHandle;
	FDelegateHandle CompleteHandle;
};
