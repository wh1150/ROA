// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Async/TaskGraphInterfaces.h"
#include "Components/GameStateComponent.h"
#include "Engine/StreamableManager.h"
#include "LoadingProcessInterface.h"
#include "UObject/PrimaryAssetId.h"

#include "TerExperienceManagerComponent.generated.h"

namespace UE::GameFeatures { struct FResult; }

class UTerExperienceDefinition;
class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMeshComponent;
class UMaterialInterface;
class FTerExperienceActionActivationBarrier;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnTerExperienceLoaded, const UTerExperienceDefinition* /*Experience*/);

UENUM(BlueprintType)
enum class ETerExperienceLoadState : uint8
{
	Unloaded,
	Loading,
	LoadingGameFeatures,
	LoadingChaosTestingDelay,
	ExecutingActions,
	WarmingUp,
	Loaded,
	Deactivating,
	PreparingWorld,
	Failed
};

UENUM(BlueprintType)
enum class ETerExperiencePSOState : uint8
{
	Disabled,
	ProfileSelected,
	Precaching,
	WaitingForPSO,
	WarmupComplete,
	Completed
};

UENUM(BlueprintType)
enum class ETerExperiencePreloadState : uint8
{
	None,
	Loading,
	Ready,
	Failed
};

USTRUCT(BlueprintType)
struct FTerExperienceDebugSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	FString CurrentExperienceId;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	FString PendingExperienceId;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	ETerExperienceLoadState LoadState = ETerExperienceLoadState::Unloaded;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	ETerExperiencePreloadState ServerPreloadState = ETerExperiencePreloadState::None;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	ETerExperiencePreloadState LocalPreloadState = ETerExperiencePreloadState::None;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	ETerExperiencePSOState PSOState = ETerExperiencePSOState::Disabled;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	int32 RemainingPSOPrecompileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	float CurrentLoadProgress = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	float PendingLoadProgress = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	int32 CurrentLoadedAssetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	int32 CurrentTotalAssetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	int32 PendingLoadedAssetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	int32 PendingTotalAssetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	bool bIsAuthority = false;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Experience")
	FString LastError;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnTerExperienceDebugStateChanged, const FTerExperienceDebugSnapshot& /*Snapshot*/);

UCLASS(MinimalAPI)
class UTerExperienceManagerComponent final : public UGameStateComponent, public ILoadingProcessInterface
{
	GENERATED_BODY()

public:
	TERGAME_API UTerExperienceManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	TERGAME_API virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of UActorComponent interface

	//~ILoadingProcessInterface interface
	TERGAME_API virtual bool ShouldShowLoadingScreen(FString& OutReason) const override;
	//~End of ILoadingProcessInterface

	TERGAME_API void SetCurrentExperience(FPrimaryAssetId ExperienceId);

	TERGAME_API void CallOrRegister_OnExperienceLoaded_HighPriority(FOnTerExperienceLoaded::FDelegate&& Delegate);
	TERGAME_API void CallOrRegister_OnExperienceLoaded(FOnTerExperienceLoaded::FDelegate&& Delegate);
	TERGAME_API void CallOrRegister_OnExperienceLoaded_LowPriority(FOnTerExperienceLoaded::FDelegate&& Delegate);

	TERGAME_API const UTerExperienceDefinition* GetCurrentExperienceChecked() const;
	TERGAME_API bool IsExperienceLoaded() const;
	TERGAME_API void FailExperienceLoad(const FString& Error);
	/** Recheck pipelines/textures after a save/respawn changes the avatar or camera. */
	TERGAME_API void PreparePresentationResources();

	UFUNCTION(BlueprintCallable, Category="Ter|Experience")
	TERGAME_API bool RequestPreloadExperience(FPrimaryAssetId ExperienceId);

	UFUNCTION(BlueprintPure, Category="Ter|Experience")
	TERGAME_API FTerExperienceDebugSnapshot GetDebugSnapshot() const;

	FOnTerExperienceDebugStateChanged& OnDebugStateChanged() { return OnDebugStateChangedEvent; }

private:
	friend class FTerLoadingReadinessTest;
	friend class FTerNiagaraWarmupReadinessTest;
	static bool CanFinishTextureStreaming(double Elapsed, int32 PendingCount, uint64 QuietFrames);
	UFUNCTION()
	void OnRep_CurrentExperience();

	UFUNCTION()
	void OnRep_PendingExperienceId();

	void OnCurrentExperienceDefinitionLoaded(FPrimaryAssetId ExperienceId);
	void StartExperienceLoad();
	void BeginExperiencePSOPhase();
	void OnExperienceLoadComplete();
	void OnGameFeaturePluginLoadComplete(const UE::GameFeatures::FResult& Result);
	void OnExperienceFullLoadCompleted();
	void PollWorldPreparation();
	void BeginNiagaraWarmup();
	void PollNiagaraWarmup();
	void FinishNiagaraWarmup();
	void CollectAnimationNiagaraSystems(TArray<UNiagaraSystem*>& OutSystems) const;
	void BeginExperiencePSOPrecacheWait();
	void BeginRenderWarmup();
	bool PollRenderWarmup();
	void ReleaseRenderWarmup();
	void PollExperiencePSOPrecache();
	void FinishExperiencePSOPrecache();
	void BeginTextureStreamingWait();
	void PollTextureStreamingWait();
	void FinishTextureStreamingWait();
	void ReleaseNiagaraWarmupComponents();
	void CompleteExperienceLoad();

	void BeginPendingExperiencePreload();
	void OnPendingExperiencePrimaryLoaded();
	void OnPendingExperienceAssetsLoaded();
	void CompletePendingPreload();
	void BroadcastDebugStateChanged();
	void SetPendingPreloadFailed(const FString& Error);
	void CollectExperienceAssetIds(const UTerExperienceDefinition* Experience, TSet<FPrimaryAssetId>& OutAssetIds) const;

	void OnActionDeactivationCompleted();
	void OnAllActionsDeactivated();

private:
	UPROPERTY(ReplicatedUsing=OnRep_CurrentExperience)
	TObjectPtr<const UTerExperienceDefinition> CurrentExperience;

	UPROPERTY(ReplicatedUsing=OnRep_PendingExperienceId)
	FPrimaryAssetId PendingExperienceId;

	UPROPERTY(Replicated)
	ETerExperiencePreloadState ServerPreloadState = ETerExperiencePreloadState::None;

	ETerExperienceLoadState LoadState = ETerExperienceLoadState::Unloaded;
	ETerExperiencePreloadState LocalPreloadState = ETerExperiencePreloadState::None;
	ETerExperiencePSOState PSOState = ETerExperiencePSOState::Disabled;
	bool bWaitingForExperiencePSOPrecache = false;
	uint64 ActivePSOUsageMask = 0;
	uint32 RemainingPSOPrecompileCount = 0;
	uint32 PeakPSOPrecompileCount = 0;
	uint64 PSOPrecacheLastPendingFrame = 0;
	double PSOPrecacheWaitStartTime = 0.0;
	bool bWaitingForTextureStreaming = false;
	int32 RemainingTextureStreamingCount = 0;
	double TextureStreamingWaitStartTime = 0.0;
	uint64 TextureStreamingLastPendingFrame = 0;
	bool bPresentationResourcesOnly = false;
	FString WorldPreparationReason;

	TObjectPtr<const UTerExperienceDefinition> PendingExperience;

	TSharedPtr<FStreamableHandle> ActiveLoadHandle;
	TSharedPtr<FStreamableHandle> PendingPreloadHandle;
	TSharedPtr<FTerExperienceActionActivationBarrier> ActionActivationBarrier;
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UGameFeatureAction>> ActivatedActions;
	FPrimaryAssetId LoadingExperienceId;

	int32 CurrentTotalAssetCount = 0;
	int32 PendingTotalAssetCount = 0;
	FString LastError;

	FTimerHandle ExperienceDelayTimerHandle;
	FTimerHandle PendingPreloadDelayTimerHandle;
	FTimerHandle NiagaraWarmupTimerHandle;
	FTimerHandle PSOPrecacheTimerHandle;
	FTimerHandle TextureStreamingTimerHandle;
	TArray<TObjectPtr<UNiagaraComponent>> NiagaraWarmupComponents;
	TArray<TObjectPtr<UNiagaraSystem>> NiagaraWarmupSystems;
	int32 RemainingNiagaraWarmupCount = 0;
	double NiagaraWarmupStartTime = 0.0;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> EffectWarmupComponents;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> EffectWarmupMaterials;
	FGraphEventArray EffectWarmupEvents;
	bool bRenderWarmupRequested = false;
	bool bPendingPreloadReadyPending = false;

	int32 NumGameFeaturePluginsLoading = 0;
	TArray<FString> GameFeaturePluginURLs;

	int32 NumObservedPausers = 0;
	int32 NumExpectedPausers = 0;

	FOnTerExperienceLoaded OnExperienceLoaded_HighPriority;
	FOnTerExperienceLoaded OnExperienceLoaded;
	FOnTerExperienceLoaded OnExperienceLoaded_LowPriority;
	FOnTerExperienceDebugStateChanged OnDebugStateChangedEvent;
};
