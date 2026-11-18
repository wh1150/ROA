#pragma once

#include "CoreMinimal.h"
#include "World/Streaming/TerWorldStreamingLevelState.h"

class AActor;
class APlayerController;
class ULevelStreaming;
class UWorld;

/**
 * Takes over level streaming volume evaluation for one area transition.
 *
 * The engine evaluates streaming volumes at the live camera. During a transition the departure and the
 * arrival viewpoints differ, so engine evaluation is suspended and this class applies the goals itself:
 * load the arrival levels, show them, and release the departure-only levels at commit.
 *
 * Owned by value by UTerWorldStreamingSubsystem. The subsystem keeps transition ownership, GC and polling.
 */
class TERGAME_API FTerStreamingVolumeControl
{
public:
	FTerStreamingVolumeControl() = default;
	FTerStreamingVolumeControl(const FTerStreamingVolumeControl&) = delete;
	FTerStreamingVolumeControl& operator=(const FTerStreamingVolumeControl&) = delete;

	bool IsSuspended() const;
	bool HasDestination() const;
	bool IsCommitted() const;
	bool HasMovementStarted() const;

	/** A resume diagnostic is still waiting for the engine to evaluate volumes again. */
	bool HasPendingResumeCheck() const;

	/** Another system changed the volume update delay while this class had it suspended. */
	bool WasSuspensionChangedExternally(const UWorld& World) const;

	APlayerController* GetViewPlayer() const;
	const FVector& GetDestinationViewLocation() const;

	/** Stops engine volume evaluation and records the departure state of every volume-controlled level. */
	void Suspend(UWorld& World);

	/** False once the suspension was lost or departure restoration has begun. */
	bool CanSetDestination(const UWorld& World) const;

	/**
	 * Evaluates the volumes at the arrival viewpoint. Can be called again when the viewpoint changes.
	 * On failure the caller decides whether to restore the departure state.
	 */
	bool SetDestination(
		UWorld& World,
		APlayerController* InViewPlayer,
		const FVector& ViewLocation,
		const AActor* Host,
		FText& Error);

	/** Arrival levels become visible as their volumes ask. Before this they are only loaded. */
	void BeginActivation();

	/** Departure-only levels are hidden and unloaded from the next Apply(). */
	void BeginCommit();

	/** Ignored unless BeginCommit() ran in this suspension. */
	void MarkCommitted();

	/** After movement started, Restore() is ignored until the caller clears the flag. */
	void SetMovementStarted(bool bStarted);

	/**
	 * Writes the current goals to the engine. OnSourceReleaseIssued receives the key of each departure-only
	 * level right before its hide/unload goal is written.
	 */
	void Apply(TFunctionRef<void(FName)> OnSourceReleaseIssued);

	/** Returns every touched level to its departure state. Final until End(). */
	void Restore();

	/**
	 * Restores block flags and engine volume evaluation, and forgets all state.
	 * Returns true if the engine resumed and the caller should keep polling for the resume diagnostic.
	 */
	bool End(UWorld& World, bool bResume);

	/** Logs levels whose goal changed when the engine evaluated volumes again. */
	void CheckResume(UWorld& World);

	/** A non-empty Error means a touched level can never reach its goal. */
	bool AreTargetsReady(FText& Error) const;

	void AppendBlockedTargets(FString& Details) const;

private:
	/** Only moves forward. Restoring and movement are independent of it. */
	enum class EPhase : uint8
	{
		Inactive,
		Suspended,
		DestinationSet,
		Activating,
		Committing,
		Committed
	};

	struct FVolumeState
	{
		TWeakObjectPtr<ULevelStreaming> Level;

		/** What engine volume evaluation wants at the departure viewpoint. Restore() returns to this. */
		FTerStreamingGoal Source;

		/** What this class currently asks the level to do. */
		FTerStreamingGoal Target;

		bool bSourceInside = false;
		bool bInitialVisible = false;
		bool bPreloadVisible = false;
		bool bAffectsLoading = false;
		bool bDestinationInside = false;
		bool bDestinationVisible = false;
		bool bDestinationBlocking = false;
		bool bOriginalBlocking = false;
		bool bOriginalBlockOnUnload = false;
		bool bLastBlocking = false;
		bool bTouched = false;
		bool bApplied = false;
	};

	void AdvanceTo(EPhase NewPhase);
	void CaptureStates(UWorld& World);
	void UpdateTargets();
	bool ValidateHost(const AActor* Host, FText& Error) const;

	TMap<FName, FVolumeState> States;
	TMap<TWeakObjectPtr<ULevelStreaming>, FTerStreamingGoal> ResumeStates;
	TWeakObjectPtr<APlayerController> ViewPlayer;
	FVector DestinationViewLocation = FVector::ZeroVector;
	int32 PreviousUpdateDelay = 0;
	EPhase Phase = EPhase::Inactive;
	bool bRestoring = false;
	bool bMovementStarted = false;
};
