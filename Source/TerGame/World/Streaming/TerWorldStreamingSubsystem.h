#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Streaming/TerWorldStreamingDefinition.h"
#include "TimerManager.h"
#include "TerWorldStreamingSubsystem.generated.h"

class ULevelStreaming;
class AActor;
class UDataLayerAsset;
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
	TSet<FName> CheckedParticipantLevels;
	ETerWorldStreamingStatus Status = ETerWorldStreamingStatus::Pending;
	FText Error;
	double Deadline = 0.0;
	uint64 EarliestFrame = 0;
	bool bActivation = false;
	bool bCommit = false;
	bool bResolved = false;
	bool bNotify = true;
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
	void CancelRequest(FGuid RequestId);
	void ReleaseFlow(UObject* Owner, FGuid FlowId);
	ETerWorldStreamingStatus GetRequestStatus(FGuid RequestId, FText& Error) const;
	bool TryAcquireTransition(UObject* Owner, FGuid RequestId);
	void ReleaseTransition(UObject* Owner, FGuid RequestId);
	bool IsTransitionHeld() const;
	bool IsRestoring() const;
	FGuid GetRestorationId() const;
	bool HasRestorationFailed() const;
	bool IsSettled() const;
	FTerWorldStreamingFinished OnRequestFinished;
	FTerWorldRestorationFinished OnRestorationFinished;

private:
	FGuid StartRequest(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition, bool bActivation);
	bool ResolveTargets(FTerWorldStreamingRequest& Request, FText& Error);
	bool RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error);
	bool RegisterDataLayer(UDataLayerAsset* Target, FName& Key, FText& Error);
	bool ValidateLevelParticipants(FTerWorldStreamingRequest& Request, FName Key, FText& Error);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void Poll();
	void Wake();
	void ApplyTargets();
	void GetDesiredState(FName Key, bool& bLoaded, bool& bVisible) const;
	bool IsTargetReady(FName Key, bool bLoaded, bool bVisible, FText& Error) const;
	void FailRequest(FGuid RequestId, const FText& Error);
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
