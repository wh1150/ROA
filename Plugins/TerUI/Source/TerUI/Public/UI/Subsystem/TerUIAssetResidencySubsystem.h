#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIAssetResidencySubsystem.generated.h"

struct FStreamableHandle;
class UTerUIAssetLease;
class UTerUIAssetResidencySubsystem;

UENUM(BlueprintType)
enum class ETerUIAssetLoadResult : uint8
{
	Succeeded,
	InvalidRequest,
	LoadFailed,
	Cancelled
};

UENUM(BlueprintType)
enum class ETerUIAssetLeaseState : uint8
{
	Loading,
	Ready,
	Failed,
	Released
};

DECLARE_DELEGATE_TwoParams(
	FTerUIAssetLeaseCompletedNative,
	ETerUIAssetLoadResult,
	UTerUIAssetLease*);

DECLARE_DYNAMIC_DELEGATE_TwoParams(
	FTerUIAssetLeaseCompleted,
	ETerUIAssetLoadResult, Result,
	UTerUIAssetLease*, Lease);

/**
 * Keeps one asynchronous asset request resident until Release is called.
 * Multiple leases and project-specific loaders can safely own the same asset;
 * Unreal's StreamableManager keeps it resident until every owner releases it.
 * The caller must keep the lease in a UPROPERTY (or another strong UObject reference)
 * for as long as residency is required.
 */
UCLASS(BlueprintType)
class TERUI_API UTerUIAssetLease : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Ter|UI|Assets")
	void Release();

	UFUNCTION(BlueprintPure, Category = "Ter|UI|Assets")
	ETerUIAssetLeaseState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Ter|UI|Assets")
	bool IsReady() const { return State == ETerUIAssetLeaseState::Ready; }

	UFUNCTION(BlueprintPure, Category = "Ter|UI|Assets")
	void GetLoadedAssets(TArray<UObject*>& OutAssets) const;

	virtual void BeginDestroy() override;

private:
	friend class UTerUIAssetResidencySubsystem;

	void Initialize(
		UTerUIAssetResidencySubsystem* InOwner,
		const TArray<TSoftObjectPtr<UObject>>& InAssets,
		FTerUIAssetLeaseCompletedNative InNativeCompletion,
		FTerUIAssetLeaseCompleted InDynamicCompletion);
	void StartLoading();
	void HandleLoadCompleted();
	void Complete(ETerUIAssetLoadResult Result);
	void ReleaseInternal(bool bNotifyCancellation);

	TWeakObjectPtr<UTerUIAssetResidencySubsystem> Owner;
	TArray<TSoftObjectPtr<UObject>> RequestedAssets;
	TSharedPtr<FStreamableHandle> Handle;
	FTerUIAssetLeaseCompletedNative NativeCompletion;

	UPROPERTY(Transient)
	FTerUIAssetLeaseCompleted DynamicCompletion;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> LoadedAssets;

	UPROPERTY(Transient)
	ETerUIAssetLeaseState State = ETerUIAssetLeaseState::Released;
};

/**
 * Creates explicit residency leases for feature prewarm and custom on-demand flows.
 * It deliberately delegates loading and cross-owner reference tracking to AssetManager.
 */
UCLASS()
class TERUI_API UTerUIAssetResidencySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UTerUIAssetLease* AcquireAssetsAsync(
		const TArray<TSoftObjectPtr<UObject>>& Assets,
		FTerUIAssetLeaseCompletedNative OnComplete = FTerUIAssetLeaseCompletedNative());

	UFUNCTION(BlueprintCallable, Category = "Ter|UI|Assets", meta = (DisplayName = "Acquire UI Assets Async"))
	UTerUIAssetLease* K2_AcquireAssetsAsync(
		const TArray<TSoftObjectPtr<UObject>>& Assets,
		FTerUIAssetLeaseCompleted OnComplete);

private:
	friend class UTerUIAssetLease;

	UTerUIAssetLease* CreateLease(
		const TArray<TSoftObjectPtr<UObject>>& Assets,
		FTerUIAssetLeaseCompletedNative NativeCompletion,
		FTerUIAssetLeaseCompleted DynamicCompletion);
	void NotifyLeaseLoadFinished(UTerUIAssetLease* Lease);
	void NotifyLeaseReleased(UTerUIAssetLease* Lease);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerUIAssetLease>> PendingLeases;

	TArray<TWeakObjectPtr<UTerUIAssetLease>> ActiveLeases;
};
