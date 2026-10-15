#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UI/Subsystem/TerUIAssetResidencySubsystem.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIFontSubsystem.generated.h"

class UFont;
class UTerUIFontPreloadSet;
class UTerUIFontLease;

UENUM(BlueprintType)
enum class ETerUIFontLoadResult : uint8
{
	Succeeded,
	InvalidRequest,
	AssetLoadFailed,
	FontFaceLoadFailed,
	Cancelled,
	TimedOut
};

UENUM(BlueprintType)
enum class ETerUIFontLeaseState : uint8
{
	LoadingAssets,
	WarmingFontFaces,
	Ready,
	Failed,
	Released
};

DECLARE_DELEGATE_TwoParams(
	FTerUIFontLeaseCompleted,
	ETerUIFontLoadResult,
	UTerUIFontLease*);

/** Keeps one collection of font preload sets resident until Release is called. */
UCLASS(BlueprintType)
class TERUI_API UTerUIFontLease : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Ter|UI|Fonts")
	void Release();

	UFUNCTION(BlueprintPure, Category = "Ter|UI|Fonts")
	ETerUIFontLeaseState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Ter|UI|Fonts")
	bool IsReady() const { return State == ETerUIFontLeaseState::Ready; }

	virtual void BeginDestroy() override;

private:
	friend class UTerUIFontSubsystem;

	struct FLoadedWarmupEntry
	{
		FSoftObjectPath FontPath;
		TWeakObjectPtr<UFont> Font;
		FName TypefaceFontName;
		float FontSize = 24.0f;
		FString WarmupText;
	};

	void Initialize(
		class UTerUIFontSubsystem* InOwner,
		const TArray<TSoftObjectPtr<UTerUIFontPreloadSet>>& InFontSets,
		FTerUIFontLeaseCompleted InCompletion);
	void StartLoading();
	void HandleSetAssetsLoaded(ETerUIAssetLoadResult Result, UTerUIAssetLease* Lease);
	void HandleFontAssetsLoaded(ETerUIAssetLoadResult Result, UTerUIAssetLease* Lease);
	void PollFontFaceReadiness();
	void Complete(ETerUIFontLoadResult Result);
	void ReleaseInternal(bool bNotifyCancellation);

	TWeakObjectPtr<UTerUIFontSubsystem> Owner;
	TArray<TSoftObjectPtr<UTerUIFontPreloadSet>> RequestedFontSets;
	TArray<FLoadedWarmupEntry> LoadedWarmupEntries;
	FTerUIFontLeaseCompleted Completion;
	double WarmupStartTimeSeconds = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UTerUIAssetLease> SetAssetLease;

	UPROPERTY(Transient)
	TObjectPtr<UTerUIAssetLease> FontAssetLease;

	UPROPERTY(Transient)
	ETerUIFontLeaseState State = ETerUIFontLeaseState::Released;
};

/** Loads UI font assets and waits until Slate has finished lazy-loading their font faces. */
UCLASS()
class TERUI_API UTerUIFontSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UTerUIFontLease* AcquireFontSetsAsync(
		const TArray<TSoftObjectPtr<UTerUIFontPreloadSet>>& FontSets,
		FTerUIFontLeaseCompleted OnComplete = FTerUIFontLeaseCompleted());

private:
	friend class UTerUIFontLease;

	void QueueFontFaceWarmup(UTerUIFontLease* Lease);
	void NotifyLeaseLoadFinished(UTerUIFontLease* Lease);
	void NotifyLeaseReleased(UTerUIFontLease* Lease);
	bool TickFontFaceWarmups(float DeltaTime);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerUIFontLease>> PendingWarmupLeases;

	TArray<TWeakObjectPtr<UTerUIFontLease>> ActiveLeases;
	FTSTicker::FDelegateHandle WarmupTickerHandle;
};
