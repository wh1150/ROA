#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Streaming/TerWorldStreamingDefinition.h"
#include "TimerManager.h"
#include "TerWorldStreamingSubsystem.generated.h"

class ULevelStreaming;
class AActor;
class UDataLayerAsset;
class APlayerController;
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

USTRUCT()
struct FTerWorldStreamingState
{
	GENERATED_BODY()
	
	UPROPERTY()
	TWeakObjectPtr<ULevelStreaming> Level;
	
	UPROPERTY()
	TObjectPtr<UDataLayerAsset> DataLayer;
	
	bool bDefaultLoaded = false;
	bool bDefaultVisible = false;
	bool bLoaded = false;
	bool bVisible = false;
};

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
	TMap<FName, TPair<bool, bool>> AppliedLevelTargets;
	FGuid VolumeTransitionId;
	TSharedPtr<FStreamableHandle> AssetLoad;
};

/** World-local load/visibility execution. Save/WorldProgress retain ownership of permanent gameplay facts. */
UCLASS()
class TERGAME_API UTerWorldStreamingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	FGuid RequestPreload(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition);
	FGuid RequestActivation(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition);
	bool CommitTransition(FGuid RequestId);
	/** Remains available after failure, until the streaming request is cancelled. */
	bool HasTransitionSourceReleaseStarted(FGuid RequestId, FName* OutSourceLevel = nullptr) const;
	void CancelRequest(FGuid RequestId);
	void ReleaseFlow(UObject* Owner, FGuid FlowId);
	ETerWorldStreamingStatus GetRequestStatus(FGuid RequestId, FText& Error) const;
	bool TryAcquireTransition(UObject* Owner, FGuid RequestId, bool bDeferStreamingGC = false);
	void ReleaseTransition(UObject* Owner, FGuid RequestId);
	bool IsTransitionHeld() const;
	bool IsRestoring() const;
	FGuid GetRestorationId() const;
	bool HasRestorationFailed() const;
	bool IsSettled() const;
	bool ValidateTransitionHost(UObject* RequestOwner, const UTerWorldStreamingDefinition* Definition, FText& Error) const;
	bool SetTransitionDestination(UObject* Owner, APlayerController* ViewPlayer, const FVector& ViewLocation, FText& Error);
	/** False with an empty error means activation must wait for the refreshed destination. */
	bool RefreshTransitionVolumes(FGuid RequestId, const FVector& ViewLocation, FText& Error);
	void LimitRequestDeadline(FGuid RequestId, double Deadline);
	/** Protect arrival residency before teleport callbacks can cancel the receiver. */
	void SetTransitionMovementStarted(UObject* Owner, FGuid RequestId);
	/** Only the receiver can authorize departure restoration after successful inverse movement. */
	void RestoreTransitionSource(UObject* Owner, FGuid RequestId);
	bool RequestTransitionGarbageCollection(FGuid RequestId, double Deadline);
	bool IsTransitionGarbageCollectionReady(FGuid RequestId);
	FTerWorldStreamingFinished OnRequestFinished;
	FTerWorldRestorationFinished OnRestorationFinished;

private:
	struct FVolumeState
	{
		TWeakObjectPtr<ULevelStreaming> Level;
		bool bSourceInside = false;
		bool bSourceLoaded = false;
		bool bSourceVisible = false;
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
		bool bLoaded = false;
		bool bVisible = false;
	};

	void CaptureVolumeStates();
	void ApplyVolumeTargets();
	void RestoreVolumeTargets();
	void EndVolumeControl(bool bResume);
	void CheckVolumeResume();
	void EndDeferredGC();
	void PollDeferredGC();
	void HandleGarbageCollectionStarted();
	void HandleGarbageCollectionComplete();
	FText DescribeBlockedTargets(const FTerWorldStreamingRequest& Request) const;
	bool AreVolumesReady(FText& Error) const;
	bool ValidateVolumeHost(FText& Error) const;
	void UpdateVolumeTargets();
	FGuid StartRequest(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition, bool bActivation);
	bool ResolveTargets(FTerWorldStreamingRequest& Request, FText& Error);
	bool RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error);
	bool RegisterDataLayer(UDataLayerAsset* Target, FName& Key, FText& Error);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void Poll();
	void Wake();
	void ApplyTargets();
	void GetDesiredState(FName Key, bool& bLoaded, bool& bVisible) const;
	bool IsTargetReady(FName Key, bool bLoaded, bool bVisible, FText& Error) const;
	void FailRequest(FGuid RequestId, const FText& Error);
	void RecordAppliedLevelTarget(FName Key, bool bLoaded, bool bVisible);
	void PreserveAppliedTransitionTargets(const FTerWorldStreamingRequest& Request);
	void DestroySource(AActor* Source);
	AActor* CreateSource(const FVector& Location, float Radius, bool bActivated);

	UPROPERTY(Transient)
	TMap<FName, FTerWorldStreamingState> States;
	
	UPROPERTY(Transient)
	TMap<FGuid, FTerWorldStreamingRequest> Requests;
	
	UPROPERTY(Transient)
	TObjectPtr<AActor> ActiveAreaSource;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> RestorationSources;
	
	TSet<FSoftObjectPath> RestorationDefinitions;
	TMap<FName, TPair<bool, bool>> InitialLevels;
	TMap<FName, FVolumeState> VolumeStates;
	TMap<TWeakObjectPtr<ULevelStreaming>, TPair<bool, bool>> VolumeResumeStates;
	TWeakObjectPtr<APlayerController> VolumePlayer;
	FVector DestinationViewLocation = FVector::ZeroVector;
	int32 PreviousVolumeUpdateDelay = 0;
	bool bVolumeUpdatesSuspended = false;
	bool bVolumeDestinationSet = false;
	bool bVolumeActivation = false;
	bool bVolumeCommit = false;
	bool bVolumesCommitted = false;
	bool bVolumeRestoring = false;
	bool bTransitionMovementStarted = false;
	bool bStreamingGCLeaseHeld = false;
	bool bDeferredGCWaiting = false;
	bool bDeferredGCRequested = false;
	bool bDeferredGCStarted = false;
	bool bDeferredGCCycleComplete = false;
	bool bDeferredGCComplete = false;
	bool bDeferredGCTimedOut = false;
	double DeferredGCDeadline = 0.0;
	FDelegateHandle GCStartedHandle;
	FDelegateHandle GCCompleteHandle;
	TWeakObjectPtr<UObject> TransitionOwner;
	FGuid TransitionId;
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
