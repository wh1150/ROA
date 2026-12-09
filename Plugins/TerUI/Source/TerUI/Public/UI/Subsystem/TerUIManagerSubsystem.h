#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UIExtensionSystem.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIManagerSubsystem.generated.h"

class ULocalPlayer;
class UGameInstance;
class UWorld;
class UCommonActivatableWidgetContainerBase;
class UTerUIActivatableWidget;
class UTerUIExtensionData;
class UTerUIPolicy;
class UUserWidget;

namespace TerUIMessageTags
{
	TERUI_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayHUDSuppression);
}

USTRUCT()
struct TERUI_API FTerUIGameplayHUDSuppressionMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWorld> World;

	UPROPERTY()
	FGuid RequestId;

	UPROPERTY()
	bool bSuppressed = false;
};

USTRUCT()
struct FTerRegisteredLayerWidget
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ULocalPlayer> LocalPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> Widget;

	UPROPERTY(Transient)
	FGameplayTag LayerTag;
};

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
DECLARE_MULTICAST_DELEGATE_OneParam(FTerUIOnRootLayoutAdded, ULocalPlayer*);

UCLASS()
class TERUI_API UTerUIManagerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// --- 생성된 위젯을 등록한다. 루트 준비 전 요청도 보관하며 실제 부착은 루트 BP 이벤트에서 처리한다.
	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	bool RegisterLayerWidget(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag, UUserWidget* Widget);

	// --- 표시 위젯의 등록을 해제한다. 부모에서의 제거는 호출자가 담당한다.
	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	void UnregisterLayerWidget(UUserWidget* Widget);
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
	bool IsPolicyInitializedForPlayer(ULocalPlayer* LocalPlayer) const;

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
	UTerUIActivatableWidget* PushWidgetForPlayer(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		TSubclassOf<UTerUIActivatableWidget> WidgetClass);

	// --- 등록된 Extension 태그의 화면을 연다. 같은 태그는 가장 높은 Priority를 사용한다.
	UFUNCTION(BlueprintCallable, Category="Ter|UI|Extensions")
	UTerUIActivatableWidget* PushExtensionWidgetForPlayer(
		ULocalPlayer* LocalPlayer, FGameplayTag LayerTag, FGameplayTag ExtensionTag);

	// --- 태그로 연 Extension 화면 중 현재 활성화된 인스턴스만 반환한다. 소유권은 레이어가 유지한다.
	UFUNCTION(BlueprintPure, Category="Ter|UI|Extensions")
	UTerUIActivatableWidget* FindActiveExtensionWidgetForPlayer(
		ULocalPlayer* LocalPlayer, FGameplayTag ExtensionTag, bool bIncludeInactive = false) const;

	UCommonActivatableWidgetContainerBase* GetLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag) const;
	bool IsWidgetInLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag,
		const UTerUIActivatableWidget* Widget) const;

	// --- 명시적으로 닫힌 Extension 화면의 약한 참조를 제거한다. 하위 화면에 의한 일시 비활성화와 구분한다.
	void ForgetExtensionWidget(UUserWidget* Widget);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void RemoveWidget(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget);
	void RemoveWidgetForPlayer(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		UTerUIActivatableWidget* Widget);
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
	int32 PushWidgetAsyncForPlayerWithResult(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
		FTerUIWidgetPushCompleted OnComplete);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void ClearLayer(FGameplayTag LayerTag);
	void ClearLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void ResetPolicy();

	void RegisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
		FTerUIExtensionRegistrationCompleted OnComplete =
			FTerUIExtensionRegistrationCompleted());
	void AcquireExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
		FTerUIExtensionRegistrationCompleted OnComplete =
			FTerUIExtensionRegistrationCompleted());
	ETerUIAsyncResult ReleaseExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	ETerUIAsyncResult UnregisterExtensionsFromData(
		TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
		bool bReleaseLoadedAssets = true);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void InjectUIExtensionsDynamic(TSoftObjectPtr<UTerUIExtensionData> ExtensionData);

	void SetGameplayHUDVisible(bool bVisible);
	bool IsGameplayHUDVisible() const { return bGameplayHUDVisible && !IsGameplayHUDSuppressed(); }
	UFUNCTION(BlueprintPure, Category = "Ter|UI")
	bool IsGameplayHUDSuppressed() const { return !HUDSuppressions.IsEmpty(); }

	FTerUIOnRootLayoutAdded& OnRootLayoutAdded() { return RootLayoutAdded; }
	FTerUIOnGameplayHUDVisibilityChanged& OnGameplayHUDVisibilityChanged()
	{
		return GameplayHUDVisibilityChanged;
	}

private:
	void HandleGameplayHUDSuppression(FGameplayTag Channel,
		const FTerUIGameplayHUDSuppressionMessage& Message);
	FGameplayMessageListenerHandle HUDSuppressionListener;
	void AttachRegisteredLayerWidgets(ULocalPlayer* LocalPlayer);

	UPROPERTY(Transient)
	TArray<FTerRegisteredLayerWidget> RegisteredLayerWidgets;
	struct FPendingWidgetRequest
	{
		uint64 Generation = 0;
		TWeakObjectPtr<ULocalPlayer> LocalPlayer;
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
		TSoftClassPtr<UTerUIPolicy> PolicyClass);
	void HandleLayoutClassLoaded(uint64 RequestGeneration);
	void CompletePolicyInitialization(uint64 RequestGeneration);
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
	int32 PushWidgetAsyncInternal(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
		FTerUIWidgetPushCompleted OnComplete);
	void HandleLocalPlayerAdded(ULocalPlayer* LocalPlayer);
	void HandleLocalPlayerRemoved(ULocalPlayer* LocalPlayer);
	void HandleGameInstanceWorldChanged(
		UGameInstance* GameInstance,
		UWorld* OldWorld,
		UWorld* NewWorld);
	void TrackLifecycleHandle(const TSharedPtr<FStreamableHandle>& Handle);
	void PruneCompletedLifecycleHandles();
	void CancelOutstandingRequests(ETerUIAsyncResult Result);

	UPROPERTY()
	TObjectPtr<UTerUIPolicy> CurrentPolicy;

	UPROPERTY()
	TArray<TObjectPtr<UTerUIExtensionData>> CachedExtensionData;

	// --- 플레이어/태그별 마지막 요청 화면. 약한 참조만 보관하며 종료 시 전체 해제한다.
	TMap<TWeakObjectPtr<ULocalPlayer>, TMap<FGameplayTag, TWeakObjectPtr<UTerUIActivatableWidget>>> PushedExtensionWidgets;


	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<UTerUIExtensionData>> PendingExtensionData;

	TArray<TSharedPtr<FStreamableHandle>> LifecycleLoadHandles;
	TMap<FSoftObjectPath, FPendingExtensionLoad> PendingExtensionLoads;
	TMap<FSoftObjectPath, TSharedPtr<FStreamableHandle>> RetainedWidgetClassHandles;
	TMap<FSoftObjectPath, TArray<FUIExtensionHandle>> RegisteredExtensionHandles;
	TMap<int32, FPendingWidgetRequest> PendingWidgetRequests;
	TMap<FSoftObjectPath, TArray<FTerUIExtensionRegistrationCompleted>> PendingExtensionRequests;
	TArray<FTerUIPolicyInitializationCompleted> PendingPolicyInitializationRequests;
	TArray<TWeakObjectPtr<ULocalPlayer>> PendingPolicyLocalPlayers;
	TMap<int32, FExperienceUIContext> ExperienceUIContexts;
	TMap<FSoftObjectPath, int32> ExtensionOwnerRefCounts;
	TSet<FSoftObjectPath> BootstrapExtensionDataPaths;
	TMap<FSoftObjectPath, uint64> ActiveExtensionRequestIds;
	TSet<FSoftObjectPath> RegisteredExtensionDataPaths;

	FTerUIOnGameplayHUDVisibilityChanged GameplayHUDVisibilityChanged;
	FTerUIOnRootLayoutAdded RootLayoutAdded;
	uint64 LifecycleGeneration = 1;
	uint64 NextExtensionRequestId = 1;
	int32 NextRequestId = 1;
	int32 NextExperienceHandle = 1;
	TSoftClassPtr<UTerUIPolicy> PendingPolicyClass;
	FDelegateHandle LocalPlayerAddedHandle;
	FDelegateHandle LocalPlayerRemovedHandle;
	FDelegateHandle GameInstanceWorldChangedHandle;
	bool bPolicyInitializationInFlight = false;
	bool bExperiencePolicyManaged = false;
	bool bGameplayHUDVisible = true;
	TSet<FGuid> HUDSuppressions;
};
