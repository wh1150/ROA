#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Streaming/TerWorldStreamingDefinition.h"
#include "World/Streaming/TerWorldStreamingGCDeferral.h"
#include "World/Streaming/TerWorldStreamingLevelState.h"
#include "World/Streaming/TerWorldStreamingVolumeControl.h"
#include "TimerManager.h"
#include "TerWorldStreamingSubsystem.generated.h"

class ULevelStreaming;
class AActor;
class UDataLayerAsset;
class APlayerController;
class ATerGameMode;
class UTerGameplayAbility_Rest;
struct FTerWorldResetMessage;
struct FStreamableHandle;

enum class ETerWorldStreamingStatus : uint8
{
	Pending,
	Ready,
	Completed,
	Failed,
	Cancelled
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FTerWorldStreamingFinished, FGuid, ETerWorldStreamingStatus);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTerWorldRestorationFinished, FGuid, bool, FText);

/** Internal bookkeeping of one controlled sublevel or Data Layer. Declared here only because reflected maps need the type. */
USTRUCT()
struct FTerWorldStreamingState
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ULevelStreaming> Level;

	UPROPERTY()
	TObjectPtr<UDataLayerAsset> DataLayer;

	/** Authored baseline. A world reset returns the target to this. */
	FTerStreamingGoal DefaultGoal;

	/** Result of the last committed transition. This is what applies when no request contributes. */
	FTerStreamingGoal CommittedGoal;
};

/** Internal bookkeeping of one request. Declared here only because reflected maps need the type. */
USTRUCT()
struct FTerWorldStreamingRequest
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UObject> Owner;

	UPROPERTY()
	TObjectPtr<UTerWorldStreamingDefinition> Definition;

	UPROPERTY()
	TObjectPtr<AActor> Source;

	/** Pending or Ready: the request still contributes its Show targets. */
	bool IsActive() const;

	FGuid FlowId;
	TArray<FName> Show;
	TArray<FName> Hide;
	ETerWorldStreamingStatus Status = ETerWorldStreamingStatus::Pending;
	FText Error;
	double Deadline = 0.0;
	double HardDeadline = 0.0;
	uint64 EarliestFrame = 0;
	bool bActivation = false;
	bool bCommit = false;
	bool bResolved = false;
	bool bNotify = true;
	bool bUsesVolumes = false;
	bool bSourceReleaseStarted = false;
	FName SourceReleaseLevel;
	TMap<FName, FTerStreamingGoal> AppliedLevelTargets;
	FGuid VolumeTransitionId;
	TSharedPtr<FStreamableHandle> AssetLoad;
};

/**
 * World-local load/visibility execution. Save/WorldProgress retain ownership of permanent gameplay facts.
 *
 * Polling runs on a world timer while deadlines use real time, so callers must not wait on this subsystem
 * while the world is paused. The pause menu refuses to open while a transition is held.
 */
UCLASS()
class TERGAME_API UTerWorldStreamingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// ---- Requests: usable by any owner ----

	/** Loads the definition's Show targets without changing what is visible. Finishes as Ready or Failed. */
	FGuid RequestPreload(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition);

	/**
	 * Releases the request and whatever it contributed. Also the normal cleanup of a Ready, Completed or
	 * Failed request: a committed result stays applied after its request is released.
	 */
	void CancelRequest(FGuid RequestId);

	/** Releases every preload request of the flow. Activation requests are left to their transition. */
	void ReleaseFlow(UObject* Owner, FGuid FlowId);

	/** Cancelled when the request is unknown. */
	ETerWorldStreamingStatus GetRequestStatus(FGuid RequestId, FText& Error) const;

	FTerWorldStreamingFinished OnRequestFinished;

	// ---- Area transition: one owner at a time, in this order ----
	//
	//  1. TryAcquireTransition            engine volume evaluation stops
	//  2. SetTransitionDestination        only when the player moves in a Sublevel world
	//  3. RequestPreload                  -> Ready
	//  4. RequestActivation               -> Ready   (LimitRequestDeadline after 3 and 4 as needed)
	//  5. RefreshTransitionVolumes        when the viewpoint may have changed since 2
	//  6. SetTransitionMovementStarted    then move the player
	//  7. CommitTransition                -> Completed
	//  8. RequestTransitionGarbageCollection, then poll IsTransitionGarbageCollectionReady
	//  9. CancelRequest for both requests, then ReleaseTransition
	//
	// On failure before 6: CancelRequest restores the departure state.
	// On failure after 6: check HasTransitionSourceReleaseStarted. If false, move the player back and call
	// RestoreTransitionSource. If true, keep the destination.

	bool TryAcquireTransition(UObject* Owner, FGuid RequestId, bool bDeferStreamingGC = false);
	void ReleaseTransition(UObject* Owner, FGuid RequestId);
	bool ValidateTransitionHost(UObject* RequestOwner, const UTerWorldStreamingDefinition* Definition, FText& Error) const;
	bool SetTransitionDestination(UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, FText& Error);
	FGuid RequestActivation(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition);
	void LimitRequestDeadline(FGuid RequestId, double Deadline);
	/** False with an empty error means activation must wait for the refreshed destination. */
	bool RefreshTransitionVolumes(FGuid RequestId, const FVector& ViewLocation, FText& Error);
	/** Protect arrival residency before teleport callbacks can cancel the receiver. */
	void SetTransitionMovementStarted(UObject* Owner, FGuid RequestId);
	bool CommitTransition(FGuid RequestId);
	/** Remains available after failure, until the streaming request is cancelled. */
	bool HasTransitionSourceReleaseStarted(FGuid RequestId, FName* OutSourceLevel = nullptr) const;
	/** Only the receiver can authorize departure restoration after successful inverse movement. */
	void RestoreTransitionSource(UObject* Owner, FGuid RequestId);
	bool RequestTransitionGarbageCollection(FGuid RequestId, double Deadline);
	/** Not a pure query: each call advances the deferred collection. Stays true once it became true. */
	bool IsTransitionGarbageCollectionReady(FGuid RequestId);

	// ---- Covered player placement (respawn, save load): shares the transition lock ----
	//
	//  1. BeginPlacement      -> Ready: the space around Location is loaded and visible
	//  2. place the player at Location
	//  3. CommitPlacement     -> Completed: space only the previous location needed is released
	//  4. EndPlacement        engine volume evaluation resumes at the live camera
	//
	// Follow the returned id with GetRequestStatus or OnRequestFinished.
	// The camera follows a placed pawn one frame late. Call EndPlacement a frame or more after placing the
	// player, otherwise the engine evaluates its volumes at the old viewpoint.

	/** Returns an invalid id and an Error when the placement cannot start (lock held, restoration running or failed). */
	FGuid BeginPlacement(UObject* Owner, APlayerController* ViewPlayer, const FVector& Location, FText& Error);

	/** Accepted only while the placement is Ready. Evaluates volumes at Location, not at the live camera. */
	bool CommitPlacement(UObject* Owner, FGuid RequestId);

	/**
	 * Ends the placement in any state. With bPlayerPlaced the departure space is never restored, so the
	 * levels under the placed player stay even if the commit was refused or never requested.
	 */
	void EndPlacement(UObject* Owner, FGuid RequestId, bool bPlayerPlaced);

	// ---- State queries and world reset restoration ----

	bool IsTransitionHeld() const;
	bool IsRestoring() const;
	/** Read right after UTerWorldResetSubsystem::RequestWorldReset returns; the reset message is delivered synchronously. */
	FGuid GetRestorationId() const;
	bool HasRestorationFailed() const;
	bool IsSettled() const;

	FTerWorldRestorationFinished OnRestorationFinished;

private:
	friend class ATerGameMode;
	friend class UTerGameplayAbility_Rest;

	static constexpr TCHAR PlayerWorldStreamingLoadingReason[] = TEXT("Waiting for player world streaming");
	static bool PollPlayerWorldStreaming(APlayerController& Controller, double& WaitStartedAt, const TCHAR* TransitionKind);

	// Requests
	FGuid StartRequest(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition, bool bActivation);
	bool ValidateRequest(UObject* Owner, FGuid FlowId, const UTerWorldStreamingDefinition* Definition, bool bActivation, FText& Error) const;
	bool ResolveTargets(FTerWorldStreamingRequest& Request, FText& Error);
	bool RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error);
	bool RegisterDataLayer(UDataLayerAsset* Target, FName& Key, FText& Error);
	void ApplyActivationDeadline(FTerWorldStreamingRequest& Request) const;
	void FailRequest(FGuid RequestId, const FText& Error);
	FText DescribeBlockedTargets(const FTerWorldStreamingRequest& Request) const;

	// Explicit targets
	FTerStreamingGoal GetDesiredGoal(FName Key) const;
	/** What this one request waits for on one of its targets. */
	FTerStreamingGoal GetExpectedGoal(const FTerWorldStreamingRequest& Request, FName Key, bool bHideTarget) const;
	bool IsTargetReady(FName Key, const FTerStreamingGoal& Goal, FText& Error) const;
	void ApplyTargets();
	void RecordAppliedLevelTarget(FName Key, const FTerStreamingGoal& Goal);
	void PreserveAppliedTransitionTargets(const FTerWorldStreamingRequest& Request);

	// Transition volumes and GC
	bool IsCurrentVolumeRequest(const FTerWorldStreamingRequest& Request) const;
	/** An area transition defers streaming GC to one collection; a covered placement lets the engine collect per level. */
	bool SetVolumeDestination(
		UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, bool bDeferStreamingGC, FText& Error);
	bool BeginVolumeCommit(const FVector& ViewLocation, bool bDeferStreamingGC);
	void MarkRequestCommitting(FTerWorldStreamingRequest& Request);
	void ApplyVolumeTargets();
	void MarkSourceReleaseStarted(FName LevelKey);
	void RestoreVolumeTargets();
	void HandleVolumeRequestEnded();
	void EndVolumeControl(bool bResume);

	// World Partition sources
	void DestroySource(AActor* Source);
	AActor* CreateSource(const FVector& Location, float Radius, bool bActivated);

	// Reset and polling
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void Wake();
	void Poll();
	void PollTransitionGuards();
	void PollRequestProgress(double Now);
	void PollRequestReadiness();
	void CompleteCommit(FTerWorldStreamingRequest& Request);
	void PollRestoration(double Now);
	void NotifyFinishedRequests();
	void StopPollingWhenIdle(double Now);

	UPROPERTY(Transient)
	TMap<FName, FTerWorldStreamingState> States;

	UPROPERTY(Transient)
	TMap<FGuid, FTerWorldStreamingRequest> Requests;

	UPROPERTY(Transient)
	TObjectPtr<AActor> ActiveAreaSource;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> RestorationSources;

	/** Reused by every covered placement: no authored targets, only the placement location and timeouts. */
	UPROPERTY(Transient)
	TObjectPtr<UTerWorldStreamingDefinition> PlacementDefinition;

	TSet<FSoftObjectPath> RestorationDefinitions;
	TMap<FName, FTerStreamingGoal> InitialLevels;
	FTerStreamingVolumeControl Volumes;
	FTerStreamingGCDeferral GCDeferral;
	TWeakObjectPtr<UObject> TransitionOwner;
	FGuid TransitionId;
	FGuid PlacementRequestId;
	FGuid RestorationId;
	FGameplayMessageListenerHandle ResetListener;
	FTimerHandle PollTimer;
	double RestorationDeadline = 0.0;
	double SettlementDeadline = 0.0;
	uint64 RestorationEarliestFrame = 0;
	bool bRestoring = false;
	bool bRestorationFailed = false;
	bool bEnding = false;
};
