#include "UI/Subsystem/TerUIManagerSubsystem.h"

#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIExtensionData.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUIManagerSettings.h"
#include "UI/TerUITagList.h"
#include "UObject/UObjectHash.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

namespace TerUIMessageTags
{
	UE_DEFINE_GAMEPLAY_TAG(GameplayHUDSuppression, "Ter.UI.Message.GameplayHUD.Suppression");
}

bool UTerUIManagerSubsystem::RegisterLayerWidget(
	ULocalPlayer* LocalPlayer, FGameplayTag LayerTag, UUserWidget* Widget)
{
	if (!LocalPlayer || !IsValid(Widget) || !LayerTag.IsValid()
		|| Widget->GetOwningLocalPlayer() != LocalPlayer) return false;
	if (RegisteredLayerWidgets.ContainsByPredicate(
		[Widget](const FTerRegisteredLayerWidget& Entry) { return Entry.Widget == Widget; })) return true;
	FTerRegisteredLayerWidget& Entry = RegisteredLayerWidgets.AddDefaulted_GetRef();
	Entry.LocalPlayer = LocalPlayer;
	Entry.Widget = Widget;
	Entry.LayerTag = LayerTag;
	if (UTerUIRootLayout* Root = CurrentPolicy ? CurrentPolicy->GetRootLayout(LocalPlayer) : nullptr)
	{
		Root->AttachLayerWidget(LayerTag, Widget);
	}
	return true;
}

void UTerUIManagerSubsystem::UnregisterLayerWidget(UUserWidget* Widget)
{
	RegisteredLayerWidgets.RemoveAll(
		[Widget](const FTerRegisteredLayerWidget& Entry) { return Entry.Widget == Widget; });
}

void UTerUIManagerSubsystem::AttachRegisteredLayerWidgets(ULocalPlayer* LocalPlayer)
{
	UTerUIRootLayout* Root = CurrentPolicy ? CurrentPolicy->GetRootLayout(LocalPlayer) : nullptr;
	if (!Root) return;
	// BP 부착 이벤트가 등록 목록을 변경해도 순회를 무효화하지 않도록 스냅샷을 사용한다.
	const TArray<FTerRegisteredLayerWidget> Widgets = RegisteredLayerWidgets;
	for (const FTerRegisteredLayerWidget& Entry : Widgets)
	{
		if (Entry.LocalPlayer == LocalPlayer && IsValid(Entry.Widget))
		{
			Root->AttachLayerWidget(Entry.LayerTag, Entry.Widget);
		}
	}
}

bool UTerUIManagerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	TArray<UClass*> DerivedClasses;
	GetDerivedClasses(GetClass(), DerivedClasses, true);
	for (const UClass* DerivedClass : DerivedClasses)
	{
		if (DerivedClass && !DerivedClass->HasAnyClassFlags(CLASS_Abstract))
		{
			return false;
		}
	}
	return true;
}

void UTerUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	auto* Messages = Collection.InitializeDependency<UGameplayMessageSubsystem>();
	HUDSuppressionListener = Messages->RegisterListener<FTerUIGameplayHUDSuppressionMessage>(
		TerUIMessageTags::GameplayHUDSuppression, this, &ThisClass::HandleGameplayHUDSuppression);
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		LocalPlayerAddedHandle = GameInstance->OnLocalPlayerAddedEvent.AddUObject(
			this, &ThisClass::HandleLocalPlayerAdded);
		LocalPlayerRemovedHandle = GameInstance->OnLocalPlayerRemovedEvent.AddUObject(
			this, &ThisClass::HandleLocalPlayerRemoved);
	}
	GameInstanceWorldChangedHandle = FWorldDelegates::OnGameInstanceWorldChanged.AddUObject(
		this, &ThisClass::HandleGameInstanceWorldChanged);

	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionAssets;
	GetConfiguredExtensionDataAssets(ExtensionAssets);
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionAsset : ExtensionAssets)
	{
		if (!ExtensionAsset.IsNull())
		{
			BootstrapExtensionDataPaths.Add(ExtensionAsset.ToSoftObjectPath());
			RegisterExtensionsFromData(ExtensionAsset);
		}
	}
}

void UTerUIManagerSubsystem::Deinitialize()
{
	HUDSuppressionListener.Unregister();
	HUDSuppressions.Reset();
	RegisteredLayerWidgets.Reset();
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->OnLocalPlayerAddedEvent.Remove(LocalPlayerAddedHandle);
		GameInstance->OnLocalPlayerRemovedEvent.Remove(LocalPlayerRemovedHandle);
	}
	LocalPlayerAddedHandle.Reset();
	LocalPlayerRemovedHandle.Reset();
	FWorldDelegates::OnGameInstanceWorldChanged.Remove(GameInstanceWorldChangedHandle);
	GameInstanceWorldChangedHandle.Reset();
	ResetPolicy();
	for (TPair<FSoftObjectPath, TSharedPtr<FStreamableHandle>>& Pair : RetainedWidgetClassHandles)
	{
		if (Pair.Value.IsValid())
		{
			Pair.Value->ReleaseHandle();
		}
	}
	RetainedWidgetClassHandles.Reset();
	CachedExtensionData.Reset();
	PushedExtensionWidgets.Reset();
	PendingExtensionData.Reset();
	PendingExtensionLoads.Reset();
	PendingExtensionRequests.Reset();
	ActiveExtensionRequestIds.Reset();
	RegisteredExtensionDataPaths.Reset();
	ExperienceUIContexts.Reset();
	ExtensionOwnerRefCounts.Reset();
	BootstrapExtensionDataPaths.Reset();
	Super::Deinitialize();
}

void UTerUIManagerSubsystem::InitializePolicy(ULocalPlayer* LocalPlayer)
{
	InitializePolicyWithResult(LocalPlayer, FTerUIPolicyInitializationCompleted());
}

void UTerUIManagerSubsystem::InitializePolicyWithResult(
	ULocalPlayer* LocalPlayer,
	FTerUIPolicyInitializationCompleted OnComplete)
{
	InitializePolicyClassWithResult(LocalPlayer, GetConfiguredPolicyClass(), MoveTemp(OnComplete));
}

void UTerUIManagerSubsystem::InitializePolicyClassWithResult(
	ULocalPlayer* LocalPlayer,
	TSoftClassPtr<UTerUIPolicy> PolicyClass,
	FTerUIPolicyInitializationCompleted OnComplete)
{
	UE_LOG(LogTemp, Display, TEXT("[NKMStartup][UI] InitializePolicy. LocalPlayer=%s Policy=%s CurrentPolicy=%s InFlight=%s"),
		*GetNameSafe(LocalPlayer), *PolicyClass.ToString(),
		*GetNameSafe(CurrentPolicy),
		bPolicyInitializationInFlight ? TEXT("true") : TEXT("false"));
	if (!IsValid(LocalPlayer) || PolicyClass.IsNull())
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest);
		return;
	}
	if (CurrentPolicy)
	{
		const bool bMatchesCurrentPolicy = PolicyClass.Get()
			? CurrentPolicy->IsA(PolicyClass.Get())
			: FSoftObjectPath(CurrentPolicy->GetClass()) == PolicyClass.ToSoftObjectPath();
		const bool bHadLayout = CurrentPolicy->GetRootLayout(LocalPlayer) != nullptr;
		const bool bLayoutReady = bMatchesCurrentPolicy && CurrentPolicy->CreateLayout(LocalPlayer);
		if (bLayoutReady && !bHadLayout)
		{
			AttachRegisteredLayerWidgets(LocalPlayer);
			RootLayoutAdded.Broadcast(LocalPlayer);
		}
		OnComplete.ExecuteIfBound(bLayoutReady
			? ETerUIAsyncResult::Succeeded
			: (bMatchesCurrentPolicy ? ETerUIAsyncResult::NotReady : ETerUIAsyncResult::InvalidRequest));
		return;
	}
	if (bPolicyInitializationInFlight && PendingPolicyClass != PolicyClass)
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest);
		return;
	}

	PendingPolicyInitializationRequests.Add(MoveTemp(OnComplete));
	PendingPolicyLocalPlayers.Add(LocalPlayer);
	if (bPolicyInitializationInFlight)
	{
		return;
	}

	bPolicyInitializationInFlight = true;
	PendingPolicyClass = PolicyClass;
	const uint64 RequestGeneration = LifecycleGeneration;
	if (PolicyClass.Get())
	{
		HandlePolicyClassLoaded(RequestGeneration, PolicyClass);
		return;
	}

	TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		PolicyClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, RequestGeneration, PolicyClass]()
		{
			HandlePolicyClassLoaded(RequestGeneration, PolicyClass);
		}));
	TrackLifecycleHandle(Handle);

	if (!Handle.IsValid())
	{
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] Policy class async load request failed. Path=%s"), *PolicyClass.ToString());
		CompletePolicyInitializationRequests(ETerUIAsyncResult::LoadFailed);
	}
}

void UTerUIManagerSubsystem::HandlePolicyClassLoaded(
	uint64 RequestGeneration,
	TSoftClassPtr<UTerUIPolicy> PolicyClass)
{
	PruneCompletedLifecycleHandles();
	if (RequestGeneration != LifecycleGeneration)
	{
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] Policy class callback became stale. Generation=%llu Current=%llu"),
			RequestGeneration, LifecycleGeneration);
		return;
	}

	const TSubclassOf<UTerUIPolicy> LoadedPolicyClass = PolicyClass.Get();
	if (!LoadedPolicyClass)
	{
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] Policy class failed to load. Path=%s"), *PolicyClass.ToString());
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		CompletePolicyInitializationRequests(ETerUIAsyncResult::LoadFailed);
		return;
	}

	CurrentPolicy = NewObject<UTerUIPolicy>(this, LoadedPolicyClass);
	if (!CurrentPolicy)
	{
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] Failed to create policy object."));
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		CompletePolicyInitializationRequests(ETerUIAsyncResult::LoadFailed);
		return;
	}

	const TSoftClassPtr<UTerUIRootLayout> LayoutClass = CurrentPolicy->GetLayoutClass();
	if (LayoutClass.IsNull())
	{
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] Policy has no RootLayout class. Policy=%s"), *GetNameSafe(CurrentPolicy));
		CurrentPolicy = nullptr;
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		CompletePolicyInitializationRequests(ETerUIAsyncResult::InvalidRequest);
		return;
	}

	if (LayoutClass.Get())
	{
		CompletePolicyInitialization(RequestGeneration);
		return;
	}

	TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		LayoutClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, RequestGeneration]()
		{
			HandleLayoutClassLoaded(RequestGeneration);
		}));
	TrackLifecycleHandle(Handle);

	if (!Handle.IsValid())
	{
		CurrentPolicy = nullptr;
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		CompletePolicyInitializationRequests(ETerUIAsyncResult::LoadFailed);
	}
}

void UTerUIManagerSubsystem::HandleLayoutClassLoaded(
	uint64 RequestGeneration)
{
	PruneCompletedLifecycleHandles();
	if (RequestGeneration != LifecycleGeneration)
	{
		return;
	}

	CompletePolicyInitialization(RequestGeneration);
}

void UTerUIManagerSubsystem::CompletePolicyInitialization(
	uint64 RequestGeneration)
{
	if (RequestGeneration != LifecycleGeneration || !CurrentPolicy)
	{
		UE_LOG(LogTemp, Error, TEXT("[NKMStartup][UI] RootLayout creation failed. Generation=%llu Current=%llu Policy=%s"),
			RequestGeneration, LifecycleGeneration, *GetNameSafe(CurrentPolicy));
		CurrentPolicy = nullptr;
		bPolicyInitializationInFlight = false;
		PendingPolicyClass.Reset();
		CompletePolicyInitializationRequests(ETerUIAsyncResult::LoadFailed);
		return;
	}

	bPolicyInitializationInFlight = false;
	PendingPolicyClass.Reset();
	TArray<FTerUIPolicyInitializationCompleted> Waiters = MoveTemp(PendingPolicyInitializationRequests);
	TArray<TWeakObjectPtr<ULocalPlayer>> LocalPlayers = MoveTemp(PendingPolicyLocalPlayers);
	PendingPolicyInitializationRequests.Reset();
	PendingPolicyLocalPlayers.Reset();
	bool bAnyLayoutCreated = false;
	for (int32 Index = 0; Index < Waiters.Num(); ++Index)
	{
		ULocalPlayer* LocalPlayer = LocalPlayers.IsValidIndex(Index) ? LocalPlayers[Index].Get() : nullptr;
		const bool bHadLayout = LocalPlayer && CurrentPolicy->GetRootLayout(LocalPlayer);
		const bool bLayoutCreated = LocalPlayer && CurrentPolicy->CreateLayout(LocalPlayer);
		bAnyLayoutCreated |= bLayoutCreated;
		if (bLayoutCreated && !bHadLayout)
		{
			AttachRegisteredLayerWidgets(LocalPlayer);
			RootLayoutAdded.Broadcast(LocalPlayer);
		}
		Waiters[Index].ExecuteIfBound(
			bLayoutCreated ? ETerUIAsyncResult::Succeeded : ETerUIAsyncResult::NotReady);
	}
	if (!bAnyLayoutCreated)
	{
		CurrentPolicy = nullptr;
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("[NKMStartup][UI] Policy and RootLayout initialized. Policy=%s CachedExtensions=%d"),
		*GetNameSafe(CurrentPolicy), CachedExtensionData.Num());
	RegisterCachedExtensions();
}

int32 UTerUIManagerSubsystem::ActivateExperienceUI(
	ULocalPlayer* LocalPlayer,
	TSoftClassPtr<UTerUIPolicy> PolicyClass,
	const TArray<TSoftObjectPtr<UTerUIExtensionData>>& ExtensionDataAssets,
	FTerUIExperienceActivationCompleted OnComplete)
{
	if (!IsValid(LocalPlayer))
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest, INDEX_NONE);
		return INDEX_NONE;
	}

	if (PolicyClass.IsNull())
	{
		PolicyClass = GetConfiguredPolicyClass();
	}
	if (PolicyClass.IsNull())
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest, INDEX_NONE);
		return INDEX_NONE;
	}

	const int32 ExperienceHandle = NextExperienceHandle++;
	FExperienceUIContext& ExperienceContext = ExperienceUIContexts.Add(ExperienceHandle);
	ExperienceContext.LocalPlayer = LocalPlayer;
	ExperienceContext.PolicyClass = PolicyClass;
	ExperienceContext.Completion = MoveTemp(OnComplete);
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (!ExtensionData.IsNull())
		{
			ExperienceContext.ExtensionDataAssets.AddUnique(ExtensionData);
		}
	}

	if (!CurrentPolicy && !bPolicyInitializationInFlight)
	{
		bExperiencePolicyManaged = true;
	}

	InitializePolicyClassWithResult(
		LocalPlayer,
		PolicyClass,
		FTerUIPolicyInitializationCompleted::CreateUObject(
			this,
			&ThisClass::HandleExperiencePolicyInitialized,
			ExperienceHandle));
	return ExperienceHandle;
}

void UTerUIManagerSubsystem::HandleExperiencePolicyInitialized(
	const ETerUIAsyncResult Result,
	const int32 ExperienceHandle)
{
	FExperienceUIContext* ExperienceContext = ExperienceUIContexts.Find(ExperienceHandle);
	if (!ExperienceContext || ExperienceContext->bCompleted)
	{
		return;
	}
	if (Result != ETerUIAsyncResult::Succeeded)
	{
		CompleteExperienceActivation(ExperienceHandle, Result);
		return;
	}

	ExperienceContext->PendingExtensionCount = ExperienceContext->ExtensionDataAssets.Num();
	if (ExperienceContext->PendingExtensionCount == 0)
	{
		CompleteExperienceActivation(ExperienceHandle, ETerUIAsyncResult::Succeeded);
		return;
	}

	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExperienceContext->ExtensionDataAssets)
	{
		AcquireExtensionsFromData(
			ExtensionData,
			FTerUIExtensionRegistrationCompleted::CreateUObject(
				this,
				&ThisClass::HandleExperienceExtensionRegistered,
				ExperienceHandle));
	}
}

void UTerUIManagerSubsystem::HandleExperienceExtensionRegistered(
	const ETerUIAsyncResult Result,
	const int32 ExperienceHandle)
{
	FExperienceUIContext* ExperienceContext = ExperienceUIContexts.Find(ExperienceHandle);
	if (!ExperienceContext || ExperienceContext->bCompleted || ExperienceContext->PendingExtensionCount <= 0)
	{
		return;
	}
	if (Result != ETerUIAsyncResult::Succeeded
		&& ExperienceContext->Result == ETerUIAsyncResult::Succeeded)
	{
		ExperienceContext->Result = Result;
	}

	--ExperienceContext->PendingExtensionCount;
	if (ExperienceContext->PendingExtensionCount == 0)
	{
		CompleteExperienceActivation(ExperienceHandle, ExperienceContext->Result);
	}
}

void UTerUIManagerSubsystem::CompleteExperienceActivation(
	const int32 ExperienceHandle,
	const ETerUIAsyncResult Result)
{
	FExperienceUIContext* ExperienceContext = ExperienceUIContexts.Find(ExperienceHandle);
	if (!ExperienceContext || ExperienceContext->bCompleted)
	{
		return;
	}
	ExperienceContext->bCompleted = true;
	FTerUIExperienceActivationCompleted Completion = MoveTemp(ExperienceContext->Completion);
	Completion.ExecuteIfBound(Result, ExperienceHandle);
}

void UTerUIManagerSubsystem::DeactivateExperienceUI(const int32 ExperienceHandle)
{
	FExperienceUIContext ExperienceContext;
	if (!ExperienceUIContexts.RemoveAndCopyValue(ExperienceHandle, ExperienceContext))
	{
		return;
	}

	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExperienceContext.ExtensionDataAssets)
	{
		ReleaseExtensionsFromData(ExtensionData);
	}

	if (ExperienceUIContexts.IsEmpty() && bExperiencePolicyManaged)
	{
		bExperiencePolicyManaged = false;
		ResetPolicy();
	}
}

void UTerUIManagerSubsystem::CompletePolicyInitializationRequests(ETerUIAsyncResult Result)
{
	TArray<FTerUIPolicyInitializationCompleted> Waiters = MoveTemp(PendingPolicyInitializationRequests);
	PendingPolicyInitializationRequests.Reset();
	PendingPolicyLocalPlayers.Reset();
	for (FTerUIPolicyInitializationCompleted& Waiter : Waiters)
	{
		Waiter.ExecuteIfBound(Result);
	}
}

UTerUIActivatableWidget* UTerUIManagerSubsystem::PushWidget(
	FGameplayTag LayerTag,
	TSubclassOf<UTerUIActivatableWidget> WidgetClass)
{
	return CurrentPolicy && WidgetClass
		? CurrentPolicy->PushWidgetToLayer(LayerTag, WidgetClass)
		: nullptr;
}

UTerUIActivatableWidget* UTerUIManagerSubsystem::PushWidgetForPlayer(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	TSubclassOf<UTerUIActivatableWidget> WidgetClass)
{
	return CurrentPolicy && WidgetClass
		? CurrentPolicy->PushWidgetToLayerForPlayer(LocalPlayer, LayerTag, WidgetClass)
		: nullptr;
}

bool UTerUIManagerSubsystem::IsPolicyInitializedForPlayer(ULocalPlayer* LocalPlayer) const
{
	return CurrentPolicy && CurrentPolicy->GetRootLayout(LocalPlayer);
}

UTerUIActivatableWidget* UTerUIManagerSubsystem::PushExtensionWidgetForPlayer(
	ULocalPlayer* LocalPlayer, FGameplayTag LayerTag, FGameplayTag ExtensionTag)
{
	if (!LocalPlayer || !ExtensionTag.IsValid() || !IsPolicyInitializedForPlayer(LocalPlayer))
	{
		return nullptr;
	}

	const bool bPassiveGuide = LayerTag == UITags::UI_Layer_GuideOverlay;
	if (UTerUIActivatableWidget* Existing = FindActiveExtensionWidgetForPlayer(LocalPlayer, ExtensionTag, bPassiveGuide))
	{
		return Existing;
	}

	UClass* WidgetClass = nullptr;
	int32 HighestPriority = MIN_int32;
	for (const UTerUIExtensionData* Data : CachedExtensionData)
	{
		if (!Data || !RegisteredExtensionDataPaths.Contains(FSoftObjectPath(Data)))
		{
			continue;
		}
		for (const FTerUIExtensionEntry& Entry : Data->ExtensionEntries)
		{
			if (Entry.ExtensionPointTag == ExtensionTag
				&& (!WidgetClass || Entry.Priority > HighestPriority))
			{
				WidgetClass = Entry.WidgetClass.Get();
				HighestPriority = Entry.Priority;
			}
		}
	}

	if (!WidgetClass || !WidgetClass->IsChildOf(UTerUIActivatableWidget::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TerUI] No activatable extension screen: %s"),
			*ExtensionTag.ToString());
		return nullptr;
	}
	UTerUIActivatableWidget* Widget = nullptr;
	if (bPassiveGuide)
	{
		APlayerController* Controller = LocalPlayer->GetPlayerController(GetGameInstance()->GetWorld());
		Widget = Controller ? CreateWidget<UTerUIActivatableWidget>(Controller, WidgetClass) : nullptr;
		if (!Widget || !RegisterLayerWidget(LocalPlayer, LayerTag, Widget) || !Widget->GetParent())
		{
			UnregisterLayerWidget(Widget);
			return nullptr;
		}
	}
	else
	{
		Widget = PushWidgetForPlayer(LocalPlayer, LayerTag, WidgetClass);
	}
	if (Widget)
	{
		for (auto It = PushedExtensionWidgets.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		PushedExtensionWidgets.FindOrAdd(LocalPlayer).Add(ExtensionTag, Widget);
	}
	return Widget;
}

UTerUIActivatableWidget* UTerUIManagerSubsystem::FindActiveExtensionWidgetForPlayer(
	ULocalPlayer* LocalPlayer, FGameplayTag ExtensionTag, bool bIncludeInactive) const
{
	const auto* Widgets = PushedExtensionWidgets.Find(LocalPlayer);
	const auto* Entry = Widgets ? Widgets->Find(ExtensionTag) : nullptr;
	UTerUIActivatableWidget* Widget = Entry ? Entry->Get() : nullptr;
	return Widget && (bIncludeInactive || Widget->IsActivated()) ? Widget : nullptr;
}

UCommonActivatableWidgetContainerBase* UTerUIManagerSubsystem::GetLayerForPlayer(ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag) const
{
	const UTerUIRootLayout* Root = CurrentPolicy && LocalPlayer ? CurrentPolicy->GetRootLayout(LocalPlayer) : nullptr;
	return Root ? Root->GetLayerWidget(LayerTag) : nullptr;
}

bool UTerUIManagerSubsystem::IsWidgetInLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag,
	const UTerUIActivatableWidget* Widget) const
{
	const UCommonActivatableWidgetContainerBase* Layer = GetLayerForPlayer(LocalPlayer, LayerTag);
	return Widget && Layer && Layer->GetWidgetList().Contains(Widget);
}

void UTerUIManagerSubsystem::ForgetExtensionWidget(UUserWidget* Widget)
{
	for (auto& PlayerEntries : PushedExtensionWidgets)
	{
		for (auto It = PlayerEntries.Value.CreateIterator(); It; ++It)
		{
			if (!It.Value().IsValid() || It.Value().Get() == Widget)
			{
				It.RemoveCurrent();
			}
		}
	}
}

void UTerUIManagerSubsystem::RemoveWidget(
	FGameplayTag LayerTag,
	UTerUIActivatableWidget* Widget)
{
	if (CurrentPolicy)
	{
		CurrentPolicy->RemoveWidgetFromLayer(LayerTag, Widget);
	}
}

void UTerUIManagerSubsystem::RemoveWidgetForPlayer(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	UTerUIActivatableWidget* Widget)
{
	if (CurrentPolicy)
	{
		CurrentPolicy->RemoveWidgetFromLayerForPlayer(LocalPlayer, LayerTag, Widget);
	}
}

void UTerUIManagerSubsystem::RemoveWidgetImmediately(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget)
{
	if (CurrentPolicy) { CurrentPolicy->RemoveWidgetFromLayer(LayerTag, Widget, true); }
}

void UTerUIManagerSubsystem::PushWidgetAsync(
	FGameplayTag LayerTag,
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass)
{
	PushWidgetAsyncWithResult(LayerTag, WidgetClass, FTerUIWidgetPushCompleted());
}

int32 UTerUIManagerSubsystem::PushWidgetAsyncWithResult(
	FGameplayTag LayerTag,
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
	FTerUIWidgetPushCompleted OnComplete)
{
	return PushWidgetAsyncInternal(nullptr, LayerTag, WidgetClass, MoveTemp(OnComplete));
}

int32 UTerUIManagerSubsystem::PushWidgetAsyncForPlayerWithResult(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
	FTerUIWidgetPushCompleted OnComplete)
{
	if (!IsValid(LocalPlayer))
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest, nullptr);
		return INDEX_NONE;
	}
	return PushWidgetAsyncInternal(LocalPlayer, LayerTag, WidgetClass, MoveTemp(OnComplete));
}

int32 UTerUIManagerSubsystem::PushWidgetAsyncInternal(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass,
	FTerUIWidgetPushCompleted OnComplete)
{
	if (WidgetClass.IsNull())
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest, nullptr);
		return INDEX_NONE;
	}

	if (!CurrentPolicy)
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::NotReady, nullptr);
		return INDEX_NONE;
	}

	if (const TSubclassOf<UTerUIActivatableWidget> LoadedClass = WidgetClass.Get())
	{
		UTerUIActivatableWidget* Widget = LocalPlayer
			? PushWidgetForPlayer(LocalPlayer, LayerTag, LoadedClass)
			: PushWidget(LayerTag, LoadedClass);
		OnComplete.ExecuteIfBound(
			Widget ? ETerUIAsyncResult::Succeeded : ETerUIAsyncResult::NotReady,
			Widget);
		return INDEX_NONE;
	}

	const int32 RequestId = NextRequestId++;
	FPendingWidgetRequest& Request = PendingWidgetRequests.Add(RequestId);
	Request.Generation = LifecycleGeneration;
	Request.LocalPlayer = LocalPlayer;
	Request.LayerTag = LayerTag;
	Request.WidgetClass = WidgetClass;
	Request.Completion = OnComplete;
	Request.Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		WidgetClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, RequestId]()
		{
			HandleWidgetClassLoaded(RequestId);
		}));

	if (!Request.Handle.IsValid())
	{
		Request.Completion.ExecuteIfBound(ETerUIAsyncResult::LoadFailed, nullptr);
		PendingWidgetRequests.Remove(RequestId);
		return INDEX_NONE;
	}

	return RequestId;
}

void UTerUIManagerSubsystem::HandleWidgetClassLoaded(int32 RequestId)
{
	FPendingWidgetRequest Request;
	if (!PendingWidgetRequests.RemoveAndCopyValue(RequestId, Request))
	{
		return;
	}

	if (Request.Generation != LifecycleGeneration)
	{
		Request.Completion.ExecuteIfBound(ETerUIAsyncResult::Stale, nullptr);
		return;
	}

	const TSubclassOf<UTerUIActivatableWidget> LoadedClass = Request.WidgetClass.Get();
	if (!LoadedClass)
	{
		Request.Completion.ExecuteIfBound(ETerUIAsyncResult::LoadFailed, nullptr);
		return;
	}

	UTerUIActivatableWidget* Widget = Request.LocalPlayer.IsValid()
		? PushWidgetForPlayer(Request.LocalPlayer.Get(), Request.LayerTag, LoadedClass)
		: PushWidget(Request.LayerTag, LoadedClass);
	Request.Completion.ExecuteIfBound(
		Widget ? ETerUIAsyncResult::Succeeded : ETerUIAsyncResult::NotReady,
		Widget);
}

void UTerUIManagerSubsystem::ClearLayer(FGameplayTag LayerTag)
{
	if (CurrentPolicy)
	{
		CurrentPolicy->ClearLayer(LayerTag);
	}
}

void UTerUIManagerSubsystem::ClearLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag)
{
	if (CurrentPolicy)
	{
		CurrentPolicy->ClearLayerForPlayer(LocalPlayer, LayerTag);
	}
}

void UTerUIManagerSubsystem::ResetPolicy()
{
	++LifecycleGeneration;
	CancelOutstandingRequests(ETerUIAsyncResult::Cancelled);
	CompletePolicyInitializationRequests(ETerUIAsyncResult::Cancelled);
	bPolicyInitializationInFlight = false;
	PendingPolicyClass.Reset();

	if (CurrentPolicy)
	{
		CurrentPolicy->DestroyLayout();
		CurrentPolicy = nullptr;
	}

	for (TPair<FSoftObjectPath, TArray<FUIExtensionHandle>>& Pair : RegisteredExtensionHandles)
	{
		for (FUIExtensionHandle& Handle : Pair.Value)
		{
			Handle.Unregister();
		}
	}
	RegisteredExtensionHandles.Reset();
	RegisteredExtensionDataPaths.Reset();
}

void UTerUIManagerSubsystem::RegisterExtensionsFromData(
	TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
	FTerUIExtensionRegistrationCompleted OnComplete)
{
	if (ExtensionData.IsNull())
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest);
		return;
	}

	const FSoftObjectPath DataPath = ExtensionData.ToSoftObjectPath();
	if (RegisteredExtensionDataPaths.Contains(DataPath))
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::Succeeded);
		return;
	}

	if (TArray<FTerUIExtensionRegistrationCompleted>* ExistingWaiters =
		PendingExtensionRequests.Find(DataPath))
	{
		ExistingWaiters->Add(MoveTemp(OnComplete));
		return;
	}

	TArray<FTerUIExtensionRegistrationCompleted>& Waiters =
		PendingExtensionRequests.Add(DataPath);
	Waiters.Add(MoveTemp(OnComplete));
	const uint64 RequestGeneration = LifecycleGeneration;
	const uint64 ExtensionRequestId = NextExtensionRequestId++;
	ActiveExtensionRequestIds.Add(DataPath, ExtensionRequestId);
	FPendingExtensionLoad& PendingLoad = PendingExtensionLoads.Add(DataPath);
	PendingLoad.RequestId = ExtensionRequestId;

	auto ContinueWithLoadedData = [this, RequestGeneration, ExtensionRequestId, ExtensionData, DataPath]()
	{
		if (!IsExtensionRequestCurrent(DataPath, ExtensionRequestId))
		{
			return;
		}

		if (RequestGeneration != LifecycleGeneration)
		{
			CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::Stale);
			return;
		}

		if (FPendingExtensionLoad* Load = PendingExtensionLoads.Find(DataPath))
		{
			Load->DataHandle.Reset();
		}

		UTerUIExtensionData* LoadedData = ExtensionData.Get();
		if (!LoadedData)
		{
			CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::LoadFailed);
			return;
		}
		PendingExtensionData.Add(DataPath, LoadedData);

		TArray<FTerUIExtensionEntry> Entries;
		LoadedData->GetExtensionEntries(Entries);
		TArray<FSoftObjectPath> WidgetClassPaths;
		for (const FTerUIExtensionEntry& Entry : Entries)
		{
			if (!Entry.WidgetClass.IsNull())
			{
				WidgetClassPaths.AddUnique(Entry.WidgetClass.ToSoftObjectPath());
			}
		}

		if (WidgetClassPaths.IsEmpty())
		{
			HandleExtensionWidgetClassesLoaded(DataPath, RequestGeneration, ExtensionRequestId);
			return;
		}

		TSharedPtr<FStreamableHandle> WidgetClassHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			WidgetClassPaths,
			FStreamableDelegate::CreateWeakLambda(this, [this, DataPath, RequestGeneration, ExtensionRequestId]()
			{
				HandleExtensionWidgetClassesLoaded(DataPath, RequestGeneration, ExtensionRequestId);
			}));
		if (FPendingExtensionLoad* Load = PendingExtensionLoads.Find(DataPath);
			Load && Load->RequestId == ExtensionRequestId)
		{
			Load->WidgetClassHandle = WidgetClassHandle;
		}
		TrackLifecycleHandle(WidgetClassHandle);
		if (!WidgetClassHandle.IsValid())
		{
			PendingExtensionData.Remove(DataPath);
			CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::LoadFailed);
		}
	};

	if (ExtensionData.Get())
	{
		ContinueWithLoadedData();
		return;
	}

	TSharedPtr<FStreamableHandle> DataHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		DataPath,
		FStreamableDelegate::CreateWeakLambda(this, ContinueWithLoadedData));
	if (FPendingExtensionLoad* Load = PendingExtensionLoads.Find(DataPath);
		Load && Load->RequestId == ExtensionRequestId)
	{
		Load->DataHandle = DataHandle;
	}
	TrackLifecycleHandle(DataHandle);
	if (!DataHandle.IsValid())
	{
		CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::LoadFailed);
	}
}

void UTerUIManagerSubsystem::AcquireExtensionsFromData(
	TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
	FTerUIExtensionRegistrationCompleted OnComplete)
{
	if (ExtensionData.IsNull())
	{
		OnComplete.ExecuteIfBound(ETerUIAsyncResult::InvalidRequest);
		return;
	}
	++ExtensionOwnerRefCounts.FindOrAdd(ExtensionData.ToSoftObjectPath());
	RegisterExtensionsFromData(ExtensionData, MoveTemp(OnComplete));
}

ETerUIAsyncResult UTerUIManagerSubsystem::ReleaseExtensionsFromData(
	TSoftObjectPtr<UTerUIExtensionData> ExtensionData)
{
	if (ExtensionData.IsNull())
	{
		return ETerUIAsyncResult::InvalidRequest;
	}
	const FSoftObjectPath DataPath = ExtensionData.ToSoftObjectPath();
	int32* RefCount = ExtensionOwnerRefCounts.Find(DataPath);
	if (!RefCount)
	{
		return ETerUIAsyncResult::InvalidRequest;
	}
	--(*RefCount);
	if (*RefCount > 0)
	{
		return ETerUIAsyncResult::Succeeded;
	}
	ExtensionOwnerRefCounts.Remove(DataPath);
	return BootstrapExtensionDataPaths.Contains(DataPath)
		? ETerUIAsyncResult::Succeeded
		: UnregisterExtensionsFromData(ExtensionData, true);
}

void UTerUIManagerSubsystem::HandleExtensionWidgetClassesLoaded(
	const FSoftObjectPath& DataPath,
	uint64 RequestGeneration,
	uint64 ExtensionRequestId)
{
	if (!IsExtensionRequestCurrent(DataPath, ExtensionRequestId))
	{
		return;
	}

	if (RequestGeneration != LifecycleGeneration)
	{
		PendingExtensionData.Remove(DataPath);
		CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::Stale);
		return;
	}

	UTerUIExtensionData* LoadedData = PendingExtensionData.FindRef(DataPath);
	if (!LoadedData)
	{
		CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::LoadFailed);
		return;
	}

	TArray<FTerUIExtensionEntry> Entries;
	LoadedData->GetExtensionEntries(Entries);
	for (const FTerUIExtensionEntry& Entry : Entries)
	{
		if (!Entry.WidgetClass.IsNull() && !Entry.WidgetClass.Get())
		{
			PendingExtensionData.Remove(DataPath);
			CompleteExtensionRequest(DataPath, ExtensionRequestId, ETerUIAsyncResult::LoadFailed);
			return;
		}

	}

	FPendingExtensionLoad CompletedLoad;
	if (PendingExtensionLoads.RemoveAndCopyValue(DataPath, CompletedLoad)
		&& CompletedLoad.RequestId == ExtensionRequestId
		&& CompletedLoad.WidgetClassHandle.IsValid())
	{
		ReleaseRetainedWidgetClasses(DataPath);
		RetainedWidgetClassHandles.Add(DataPath, MoveTemp(CompletedLoad.WidgetClassHandle));
	}

	PendingExtensionData.Remove(DataPath);
	CachedExtensionData.AddUnique(LoadedData);
	const ETerUIAsyncResult Result = RegisterExtensionData(LoadedData);
	if (Result != ETerUIAsyncResult::NotReady)
	{
		CompleteExtensionRequest(DataPath, ExtensionRequestId, Result);
	}
}

ETerUIAsyncResult UTerUIManagerSubsystem::UnregisterExtensionsFromData(
	TSoftObjectPtr<UTerUIExtensionData> ExtensionData,
	bool bReleaseLoadedAssets)
{
	if (ExtensionData.IsNull())
	{
		return ETerUIAsyncResult::InvalidRequest;
	}

	const FSoftObjectPath DataPath = ExtensionData.ToSoftObjectPath();
	if (const uint64* ExtensionRequestId = ActiveExtensionRequestIds.Find(DataPath))
	{
		PendingExtensionData.Remove(DataPath);
		CompleteExtensionRequest(DataPath, *ExtensionRequestId, ETerUIAsyncResult::Cancelled);
	}

	UnregisterExtensionHandles(DataPath);
	RegisteredExtensionDataPaths.Remove(DataPath);

	if (bReleaseLoadedAssets)
	{
		CachedExtensionData.RemoveAll([&DataPath](const TObjectPtr<UTerUIExtensionData>& Data)
		{
			return Data && FSoftObjectPath(Data.Get()) == DataPath;
		});
		ReleaseRetainedWidgetClasses(DataPath);
	}

	return ETerUIAsyncResult::Succeeded;
}

void UTerUIManagerSubsystem::InjectUIExtensionsDynamic(
	TSoftObjectPtr<UTerUIExtensionData> ExtensionData)
{
	RegisterExtensionsFromData(ExtensionData);
}

void UTerUIManagerSubsystem::RegisterCachedExtensions()
{
	for (UTerUIExtensionData* ExtensionData : CachedExtensionData)
	{
		const FSoftObjectPath DataPath(ExtensionData);
		const ETerUIAsyncResult Result = RegisterExtensionData(ExtensionData);
		if (const uint64* ExtensionRequestId = ActiveExtensionRequestIds.Find(DataPath))
		{
			CompleteExtensionRequest(DataPath, *ExtensionRequestId, Result);
		}
	}
}

ETerUIAsyncResult UTerUIManagerSubsystem::RegisterExtensionData(
	UTerUIExtensionData* ExtensionData)
{
	if (!CurrentPolicy || !ExtensionData || !GetGameInstance())
	{
		UE_LOG(LogTemp, Display, TEXT("[NKMStartup][UI] Extension registration deferred. Policy=%s Data=%s GameInstance=%s"),
			*GetNameSafe(CurrentPolicy), *GetNameSafe(ExtensionData), *GetNameSafe(GetGameInstance()));
		return ETerUIAsyncResult::NotReady;
	}

	const FSoftObjectPath DataPath(ExtensionData);
	if (RegisteredExtensionDataPaths.Contains(DataPath))
	{
		return ETerUIAsyncResult::Succeeded;
	}

	UWorld* World = GetGameInstance()->GetWorld();
	UUIExtensionSubsystem* ExtensionSubsystem = World
		? World->GetSubsystem<UUIExtensionSubsystem>()
		: nullptr;
	if (!ExtensionSubsystem)
	{
		return ETerUIAsyncResult::NotReady;
	}

	TArray<FTerUIExtensionEntry> Entries;
	ExtensionData->GetExtensionEntries(Entries);
	Entries.Sort([](const FTerUIExtensionEntry& A, const FTerUIExtensionEntry& B)
	{
		return A.Priority < B.Priority;
	});

	for (const FTerUIExtensionEntry& Entry : Entries)
	{
		if (!Entry.WidgetClass.IsNull() && !Entry.WidgetClass.Get())
		{
			return ETerUIAsyncResult::LoadFailed;
		}

	}

	TArray<FUIExtensionHandle>& ExtensionHandles = RegisteredExtensionHandles.FindOrAdd(DataPath);
	for (const FTerUIExtensionEntry& Entry : Entries)
	{
		if (!Entry.ExtensionPointTag.IsValid())
		{
			continue;
		}

		if (const TSubclassOf<UUserWidget> LoadedWidgetClass = Entry.WidgetClass.Get())
		{
			FUIExtensionHandle Handle = ExtensionSubsystem->RegisterExtensionAsWidget(
				Entry.ExtensionPointTag,
				LoadedWidgetClass,
				Entry.Priority);
			if (Handle.IsValid())
			{
				ExtensionHandles.Add(MoveTemp(Handle));
			}
		}
	}

	RegisteredExtensionDataPaths.Add(DataPath);
	UE_LOG(LogTemp, Display, TEXT("[NKMStartup][UI] Extension registered. Data=%s Entries=%d Handles=%d"),
		*DataPath.ToString(), Entries.Num(), ExtensionHandles.Num());
	return ETerUIAsyncResult::Succeeded;
}

void UTerUIManagerSubsystem::CompleteExtensionRequest(
	const FSoftObjectPath& DataPath,
	uint64 ExtensionRequestId,
	ETerUIAsyncResult Result)
{
	if (!IsExtensionRequestCurrent(DataPath, ExtensionRequestId))
	{
		return;
	}

	ActiveExtensionRequestIds.Remove(DataPath);
	FPendingExtensionLoad PendingLoad;
	if (PendingExtensionLoads.RemoveAndCopyValue(DataPath, PendingLoad)
		&& PendingLoad.RequestId == ExtensionRequestId)
	{
		const TSharedPtr<FStreamableHandle> Handles[] =
		{
			PendingLoad.DataHandle,
			PendingLoad.WidgetClassHandle
		};
		for (const TSharedPtr<FStreamableHandle>& Handle : Handles)
		{
			if (Handle.IsValid())
			{
				if (Handle->IsActive())
				{
					Handle->CancelHandle();
				}
				else
				{
					Handle->ReleaseHandle();
				}
			}
		}
	}

	TArray<FTerUIExtensionRegistrationCompleted> Waiters;
	if (PendingExtensionRequests.RemoveAndCopyValue(DataPath, Waiters))
	{
		for (FTerUIExtensionRegistrationCompleted& Waiter : Waiters)
		{
			Waiter.ExecuteIfBound(Result);
		}
	}
	PruneCompletedLifecycleHandles();
}

bool UTerUIManagerSubsystem::IsExtensionRequestCurrent(
	const FSoftObjectPath& DataPath,
	uint64 ExtensionRequestId) const
{
	const uint64* ActiveRequestId = ActiveExtensionRequestIds.Find(DataPath);
	return ActiveRequestId && *ActiveRequestId == ExtensionRequestId;
}

void UTerUIManagerSubsystem::UnregisterExtensionHandles(const FSoftObjectPath& DataPath)
{
	TArray<FUIExtensionHandle> Handles;
	if (RegisteredExtensionHandles.RemoveAndCopyValue(DataPath, Handles))
	{
		for (FUIExtensionHandle& Handle : Handles)
		{
			Handle.Unregister();
		}
	}
}

void UTerUIManagerSubsystem::ReleaseRetainedWidgetClasses(const FSoftObjectPath& DataPath)
{
	TSharedPtr<FStreamableHandle> Handle;
	if (RetainedWidgetClassHandles.RemoveAndCopyValue(DataPath, Handle) && Handle.IsValid())
	{
		Handle->ReleaseHandle();
	}
}

TSoftClassPtr<UTerUIPolicy> UTerUIManagerSubsystem::GetConfiguredPolicyClass() const
{
	return GetDefault<UTerUIManagerSettings>()->DefaultPolicyClass;
}

void UTerUIManagerSubsystem::GetConfiguredExtensionDataAssets(
	TArray<TSoftObjectPtr<UTerUIExtensionData>>& OutAssets) const
{
	OutAssets = GetDefault<UTerUIManagerSettings>()->ExtensionDataAssets;
}

void UTerUIManagerSubsystem::TrackLifecycleHandle(const TSharedPtr<FStreamableHandle>& Handle)
{
	if (Handle.IsValid())
	{
		LifecycleLoadHandles.Add(Handle);
	}
}

void UTerUIManagerSubsystem::PruneCompletedLifecycleHandles()
{
	LifecycleLoadHandles.RemoveAll([](const TSharedPtr<FStreamableHandle>& Handle)
	{
		return !Handle.IsValid() || Handle->HasLoadCompleted();
	});
}

void UTerUIManagerSubsystem::CancelOutstandingRequests(ETerUIAsyncResult Result)
{
	TArray<FPendingWidgetRequest> CancelledWidgetRequests;
	CancelledWidgetRequests.Reserve(PendingWidgetRequests.Num());
	for (TPair<int32, FPendingWidgetRequest>& Pair : PendingWidgetRequests)
	{
		CancelledWidgetRequests.Add(MoveTemp(Pair.Value));
	}
	PendingWidgetRequests.Reset();

	for (FPendingWidgetRequest& Request : CancelledWidgetRequests)
	{
		if (Request.Handle.IsValid() && Request.Handle->IsActive())
		{
			Request.Handle->CancelHandle();
		}
		Request.Completion.ExecuteIfBound(Result, nullptr);
	}

	for (TSharedPtr<FStreamableHandle>& Handle : LifecycleLoadHandles)
	{
		if (Handle.IsValid() && Handle->IsActive())
		{
			Handle->CancelHandle();
		}
	}
	LifecycleLoadHandles.Reset();
	PendingExtensionData.Reset();
	PendingExtensionLoads.Reset();
	ActiveExtensionRequestIds.Reset();

	TMap<FSoftObjectPath, TArray<FTerUIExtensionRegistrationCompleted>> CancelledExtensionRequests =
		MoveTemp(PendingExtensionRequests);
	PendingExtensionRequests.Reset();
	for (TPair<FSoftObjectPath, TArray<FTerUIExtensionRegistrationCompleted>>& Pair :
		CancelledExtensionRequests)
	{
		for (FTerUIExtensionRegistrationCompleted& Waiter : Pair.Value)
		{
			Waiter.ExecuteIfBound(Result);
		}
	}
}


void UTerUIManagerSubsystem::SetGameplayHUDVisible(bool bVisible)
{
	const bool bWasVisible = IsGameplayHUDVisible();
	bGameplayHUDVisible = bVisible;
	if (bWasVisible != IsGameplayHUDVisible())
	{
		GameplayHUDVisibilityChanged.Broadcast(IsGameplayHUDVisible());
	}
}

void UTerUIManagerSubsystem::HandleGameplayHUDSuppression(FGameplayTag Channel,
	const FTerUIGameplayHUDSuppressionMessage& Message)
{
	if (!Message.World || Message.World != GetGameInstance()->GetWorld() || !Message.RequestId.IsValid())
	{
		return;
	}

	const bool bWasVisible = IsGameplayHUDVisible();
	if (Message.bSuppressed)
	{
		HUDSuppressions.Add(Message.RequestId);
	}
	else
	{
		HUDSuppressions.Remove(Message.RequestId);
	}
	if (bWasVisible != IsGameplayHUDVisible())
	{
		GameplayHUDVisibilityChanged.Broadcast(IsGameplayHUDVisible());
	}
}

void UTerUIManagerSubsystem::HandleLocalPlayerAdded(ULocalPlayer* LocalPlayer)
{
	if (!IsValid(LocalPlayer))
	{
		return;
	}
	if (CurrentPolicy)
	{
		const bool bHadLayout = CurrentPolicy->GetRootLayout(LocalPlayer) != nullptr;
		if (CurrentPolicy->CreateLayout(LocalPlayer) && !bHadLayout)
		{
			AttachRegisteredLayerWidgets(LocalPlayer);
			RootLayoutAdded.Broadcast(LocalPlayer);
		}
	}
	else if (bPolicyInitializationInFlight)
	{
		PendingPolicyInitializationRequests.Add(FTerUIPolicyInitializationCompleted());
		PendingPolicyLocalPlayers.Add(LocalPlayer);
	}
}

void UTerUIManagerSubsystem::HandleLocalPlayerRemoved(ULocalPlayer* LocalPlayer)
{
	RegisteredLayerWidgets.RemoveAll([LocalPlayer](const FTerRegisteredLayerWidget& Entry)
	{
		return Entry.LocalPlayer == LocalPlayer;
	});
	for (int32 Index = PendingPolicyLocalPlayers.Num() - 1; Index >= 0; --Index)
	{
		if (PendingPolicyLocalPlayers[Index].Get() == LocalPlayer)
		{
			FTerUIPolicyInitializationCompleted Completion =
				MoveTemp(PendingPolicyInitializationRequests[Index]);
			PendingPolicyLocalPlayers.RemoveAtSwap(Index);
			PendingPolicyInitializationRequests.RemoveAtSwap(Index);
			Completion.ExecuteIfBound(ETerUIAsyncResult::Cancelled);
		}
	}
	if (CurrentPolicy)
	{
		CurrentPolicy->DestroyLayout(LocalPlayer);
	}
}

void UTerUIManagerSubsystem::HandleGameInstanceWorldChanged(
	UGameInstance* GameInstance,
	UWorld* OldWorld,
	UWorld* NewWorld)
{
	if (GameInstance != GetGameInstance() || OldWorld == NewWorld)
	{
		return;
	}
	const bool bWasVisible = IsGameplayHUDVisible();
	HUDSuppressions.Reset();
	if (bWasVisible != IsGameplayHUDVisible())
	{
		GameplayHUDVisibilityChanged.Broadcast(IsGameplayHUDVisible());
	}
	RegisteredLayerWidgets.RemoveAll([NewWorld](const FTerRegisteredLayerWidget& Entry)
	{
		return !IsValid(Entry.Widget) || Entry.Widget->GetWorld() != NewWorld;
	});
	for (TPair<FSoftObjectPath, TArray<FUIExtensionHandle>>& Pair : RegisteredExtensionHandles)
	{
		for (FUIExtensionHandle& Handle : Pair.Value)
		{
			Handle.Unregister();
		}
	}
	RegisteredExtensionHandles.Reset();
	RegisteredExtensionDataPaths.Reset();
	if (NewWorld)
	{
		RegisterCachedExtensions();
	}
}
