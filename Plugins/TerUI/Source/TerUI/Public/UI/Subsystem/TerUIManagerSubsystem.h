#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UIExtensionSystem.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIManagerSubsystem.generated.h"

class ULocalPlayer;
class UTerUIActivatableWidget;
class UTerUIExtensionData;
class UTerUIPolicy;

UENUM(BlueprintType)
enum class ETerUIAsyncResult : uint8
{
	Succeeded,
	InvalidRequest,
	NotReady,
	LoadFailed,
	Cancelled,
	Stale
};

DECLARE_DYNAMIC_DELEGATE_TwoParams(
	FTerUIWidgetPushCompleted,
	ETerUIAsyncResult, Result,
	UTerUIActivatableWidget*, Widget);

DECLARE_DELEGATE_OneParam(
	FTerUIExtensionRegistrationCompleted,
	ETerUIAsyncResult);

DECLARE_DELEGATE_OneParam(
	FTerUIPolicyInitializationCompleted,
	ETerUIAsyncResult);

DECLARE_DELEGATE_TwoParams(
	FTerUIExperienceActivationCompleted,
	ETerUIAsyncResult,
	int32);

DECLARE_MULTICAST_DELEGATE_OneParam(FTerUIOnGameplayHUDVisibilityChanged, bool);

UCLASS()
class TERUI_API UTerUIManagerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void InitializePolicy(ULocalPlayer* LocalPlayer);
	void InitializePolicyWithResult(
		ULocalPlayer* LocalPlayer,
		FTerUIPolicyInitializationCompleted OnComplete);
	void InitializePolicyClassWithResult(
		ULocalPlayer* LocalPlayer,
		TSoftClassPtr<UTerUIPolicy> PolicyClass,
		FTerUIPolicyInitializationCompleted OnComplete);
	bool IsPolicyInitialized() const { return CurrentPolicy != nullptr; }

	int32 ActivateExperienceUI(
		ULocalPlayer* LocalPlayer,
		TSoftClassPtr<UTerUIPolicy> PolicyClass,
		const TArray<TSoftObjectPtr<UTerUIExtensionData>>& ExtensionDataAssets,
		FTerUIExperienceActivationCompleted OnComplete);
	void DeactivateExperienceUI(int32 ExperienceHandle);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	UTerUIActivatableWidget* PushWidget(
		FGameplayTag LayerTag,
		TSubclassOf<UTerUIActivatableWidget> WidgetClass);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void RemoveWidget(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget);
	/** Immediate native removal for runtime visibility changes; preserves the existing Blueprint API. */
	void RemoveWidgetImmediately(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void PushWidgetAsync(
		FGameplayTag LayerTag,
		TSoftClassPtr<UTerUIActivatableWidget> WidgetClass);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	int32 PushWidgetAsyncWithResult(
		FGameplayTag LayerTag,
		TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
		FTerUIWidgetPushCompleted OnComplete);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void ClearLayer(FGameplayTag LayerTag);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void ResetPolicy();

	void RegisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
		FTerUIExtensionRegistrationCompleted OnComplete =
			FTerUIExtensionRegistrationCompleted());

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	ETerUIAsyncResult UnregisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
		bool bReleaseLoadedAssets = true);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void InjectUIExtensionsDynamic(TSoftObjectPtr<UTerUIExtensionData> ExtensionData);

	void SetGameplayHUDVisible(bool bVisible);
	bool IsGameplayHUDVisible() const { return bGameplayHUDVisible; }
	FTerUIOnGameplayHUDVisibilityChanged& OnGameplayHUDVisibilityChanged()
	{
		return GameplayHUDVisibilityChanged;
	}

private:
	struct FPendingWidgetRequest
	{
		uint64 Generation = 0;
		FGameplayTag LayerTag;
		TSoftClassPtr<UTerUIActivatableWidget> WidgetClass;
		FTerUIWidgetPushCompleted Completion;
		TSharedPtr<FStreamableHandle> Handle;
	};

	struct FPendingExtensionLoad
	{
		uint64 RequestId = 0;
		TSharedPtr<FStreamableHandle> DataHandle;
		TSharedPtr<FStreamableHandle> WidgetClassHandle;
	};

	struct FExperienceUIContext
	{
		TWeakObjectPtr<ULocalPlayer> LocalPlayer;
		TSoftClassPtr<UTerUIPolicy> PolicyClass;
		TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;
		FTerUIExperienceActivationCompleted Completion;
		ETerUIAsyncResult Result = ETerUIAsyncResult::Succeeded;
		int32 PendingExtensionCount = 0;
		bool bCompleted = false;
	};

	TSoftClassPtr<UTerUIPolicy> GetConfiguredPolicyClass() const;
	void GetConfiguredExtensionDataAssets(
		TArray<TSoftObjectPtr<UTerUIExtensionData>>& OutAssets) const;

	void HandlePolicyClassLoaded(
		uint64 RequestGeneration,
		TWeakObjectPtr<ULocalPlayer> LocalPlayer,
		TSoftClassPtr<UTerUIPolicy> PolicyClass);
	void HandleLayoutClassLoaded(uint64 RequestGeneration, TWeakObjectPtr<ULocalPlayer> LocalPlayer);
	void CompletePolicyInitialization(uint64 RequestGeneration, ULocalPlayer* LocalPlayer);
	void CompletePolicyInitializationRequests(ETerUIAsyncResult Result);
	void HandleExperiencePolicyInitialized(ETerUIAsyncResult Result, int32 ExperienceHandle);
	void HandleExperienceExtensionRegistered(ETerUIAsyncResult Result, int32 ExperienceHandle);
	void CompleteExperienceActivation(int32 ExperienceHandle, ETerUIAsyncResult Result);
	void RegisterCachedExtensions();
	ETerUIAsyncResult RegisterExtensionData(UTerUIExtensionData* ExtensionData);
	void HandleExtensionWidgetClassesLoaded(
		const FSoftObjectPath& DataPath,
		uint64 RequestGeneration,
		uint64 ExtensionRequestId);
	void CompleteExtensionRequest(
		const FSoftObjectPath& DataPath,
		uint64 ExtensionRequestId,
		ETerUIAsyncResult Result);
	bool IsExtensionRequestCurrent(
		const FSoftObjectPath& DataPath,
		uint64 ExtensionRequestId) const;
	void UnregisterExtensionHandles(const FSoftObjectPath& DataPath);
	void ReleaseRetainedWidgetClasses(const FSoftObjectPath& DataPath);
	void HandleWidgetClassLoaded(int32 RequestId);
	void TrackLifecycleHandle(const TSharedPtr<FStreamableHandle>& Handle);
	void PruneCompletedLifecycleHandles();
	void CancelOutstandingRequests(ETerUIAsyncResult Result);

	UPROPERTY()
	TObjectPtr<UTerUIPolicy> CurrentPolicy;

	UPROPERTY()
	TArray<TObjectPtr<UTerUIExtensionData>> CachedExtensionData;

	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<UTerUIExtensionData>> PendingExtensionData;

	TArray<TSharedPtr<FStreamableHandle>> LifecycleLoadHandles;
	TMap<FSoftObjectPath, FPendingExtensionLoad> PendingExtensionLoads;
	TMap<FSoftObjectPath, TSharedPtr<FStreamableHandle>> RetainedWidgetClassHandles;
	TMap<FSoftObjectPath, TArray<FUIExtensionHandle>> RegisteredExtensionHandles;
	TMap<int32, FPendingWidgetRequest> PendingWidgetRequests;
	TMap<FSoftObjectPath, TArray<FTerUIExtensionRegistrationCompleted>> PendingExtensionRequests;
	TArray<FTerUIPolicyInitializationCompleted> PendingPolicyInitializationRequests;
	TMap<int32, FExperienceUIContext> ExperienceUIContexts;
	TMap<FSoftObjectPath, int32> ExperienceExtensionRefCounts;
	TSet<FSoftObjectPath> BootstrapExtensionDataPaths;
	TMap<FSoftObjectPath, uint64> ActiveExtensionRequestIds;
	TSet<FSoftObjectPath> RegisteredExtensionDataPaths;

	FTerUIOnGameplayHUDVisibilityChanged GameplayHUDVisibilityChanged;
	uint64 LifecycleGeneration = 1;
	uint64 NextExtensionRequestId = 1;
	int32 NextRequestId = 1;
	int32 NextExperienceHandle = 1;
	TSoftClassPtr<UTerUIPolicy> PendingPolicyClass;
	bool bPolicyInitializationInFlight = false;
	bool bExperiencePolicyManaged = false;
	bool bGameplayHUDVisible = true;
};
