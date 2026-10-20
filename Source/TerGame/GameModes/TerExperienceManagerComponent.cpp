// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerExperienceManagerComponent.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceActionSet.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "GameModes/TerGamePhaseDefinition.h"
#include "GameModes/TerExperienceManager.h"
#include "GameFeaturesSubsystem.h"
#include "System/TerAssetManager.h"
#include "GameFeatureAction.h"
#include "GameFeaturesSubsystemSettings.h"
#include "TimerManager.h"
#include "TerLogChannels.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ShaderPipelineCache.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "LocalVertexFactory.h"
#include "Materials/MaterialInterface.h"
#include "PSOPrecache.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Suget/Scan/TerScanComponent.h"
#include "PSOPrecacheValidation.h"
#include "ContentStreaming.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/PlayerController.h"
#include "Performance/TerPSOPrecacheSubsystem.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerExperienceManagerComponent)

//@TODO: Handle failures explicitly (go into a 'completed but failed' state rather than check()-ing)
//@TODO: Do the action phases at the appropriate times instead of all at once
//@TODO: Support deactivating an experience and do the unloading actions
//@TODO: Think about what deactivation/cleanup means for preloaded assets
//@TODO: Handle deactivating game features, right now we 'leak' them enabled
//@TODO: Handle both built-in and URL-based plugins (search for colon?)

namespace TerConsoleVariables
{
	static float NiagaraWarmupDuration = 0.5f;
	static FAutoConsoleVariableRef CVarNiagaraWarmupDuration(
		TEXT("ter.Experience.NiagaraWarmupDuration"),
		NiagaraWarmupDuration,
		TEXT("How long Niagara warmup components remain active before the experience is marked loaded."),
		ECVF_Default);
	static float NiagaraWarmupTimeout = 10.0f;
	static FAutoConsoleVariableRef CVarNiagaraWarmupTimeout(
		TEXT("ter.Experience.NiagaraWarmupTimeout"),
		NiagaraWarmupTimeout,
		TEXT("Maximum seconds the loading screen waits for warmup Niagara systems to become ready to run (compiled) before continuing."),
		ECVF_Default);
	static float TextureStreamingTimeout = 5.0f;
	static FAutoConsoleVariableRef CVarTextureStreamingTimeout(
		TEXT("ter.Experience.TextureStreamingTimeout"),
		TextureStreamingTimeout,
		TEXT("Maximum seconds the loading screen waits for texture streaming around local player views before the experience is marked loaded. 0 disables the wait."),
		ECVF_Default);
	static float ExperienceLoadRandomDelayMin = 0.0f;
	static FAutoConsoleVariableRef CVarExperienceLoadRandomDelayMin(
		TEXT("lyra.chaos.ExperienceDelayLoad.MinSecs"),
		ExperienceLoadRandomDelayMin,
		TEXT("This value (in seconds) will be added as a delay of load completion of the experience (along with the random value lyra.chaos.ExperienceDelayLoad.RandomSecs)"),
		ECVF_Default);

	static float ExperienceLoadRandomDelayRange = 0.0f;
	static FAutoConsoleVariableRef CVarExperienceLoadRandomDelayRange(
		TEXT("lyra.chaos.ExperienceDelayLoad.RandomSecs"),
		ExperienceLoadRandomDelayRange,
		TEXT("A random amount of time between 0 and this value (in seconds) will be added as a delay of load completion of the experience (along with the fixed value lyra.chaos.ExperienceDelayLoad.MinSecs)"),
		ECVF_Default);

	float GetExperienceLoadDelayDuration()
	{
		return FMath::Max(0.0f, ExperienceLoadRandomDelayMin + FMath::FRand() * ExperienceLoadRandomDelayRange);
	}

	static float DebugExperienceMinVisibleDelay = 0.0f;
	static FAutoConsoleVariableRef CVarDebugExperienceMinVisibleDelay(
		TEXT("ter.Debug.Experience.MinVisibleLoadingSeconds"),
		DebugExperienceMinVisibleDelay,
		TEXT("Minimum non-blocking time that the current Experience loading state remains visible in the Ter debug UI."),
		ECVF_Default);

	static float DebugExperiencePreloadMinVisibleDelay = 0.0f;
	static FAutoConsoleVariableRef CVarDebugExperiencePreloadMinVisibleDelay(
		TEXT("ter.Debug.Experience.MinVisiblePreloadSeconds"),
		DebugExperiencePreloadMinVisibleDelay,
		TEXT("Minimum non-blocking time that the pending Experience preload remains visible in the Ter debug UI."),
		ECVF_Default);

	float GetExperienceMinVisibleDelayDuration()
	{
		return FMath::Max(0.0f, DebugExperienceMinVisibleDelay);
	}

	float GetExperiencePreloadMinVisibleDelayDuration()
	{
		return FMath::Max(0.0f, DebugExperiencePreloadMinVisibleDelay);
	}
	
	constexpr float PSOPrecachePollIntervalSeconds = 0.05f;
	// A zero queue can precede background collection. Also wait for component collection/compile events below.
	constexpr uint64 PSOPrecacheQuietFrames = 3;
	// Lets the streamer run several full updates with the fed views before in-flight requests are trusted.
	constexpr float TextureStreamingMinWaitSeconds = 0.5f;
	// Some requests never settle (e.g. budget-limited mips); stop once the in-flight count stops changing for this long.
	constexpr float TextureStreamingStallSeconds = 1.0f;

	bool DoesPSOMatchActiveExperience(uint64 ReferenceMask, uint64 PSOMask)
	{
		return (ReferenceMask & PSOMask) == ReferenceMask;
	}
}

UTerExperienceManagerComponent::UTerExperienceManagerComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
}

FTerExperienceDebugSnapshot UTerExperienceManagerComponent::GetDebugSnapshot() const
{
	FTerExperienceDebugSnapshot Snapshot;
	Snapshot.LoadState = LoadState;
	Snapshot.ServerPreloadState = ServerPreloadState;
	Snapshot.LocalPreloadState = LocalPreloadState;
	Snapshot.PSOState = PSOState;
	Snapshot.RemainingPSOPrecompileCount = static_cast<int32>(FMath::Min(RemainingPSOPrecompileCount, static_cast<uint32>(MAX_int32)));
	Snapshot.CurrentExperienceId = CurrentExperience ? CurrentExperience->GetPrimaryAssetId().ToString() : FString();
	Snapshot.PendingExperienceId = PendingExperienceId.IsValid() ? PendingExperienceId.ToString() : FString();
	Snapshot.bIsAuthority = GetOwner() && GetOwner()->HasAuthority();
	Snapshot.LastError = LastError;
	Snapshot.CurrentTotalAssetCount = CurrentTotalAssetCount;
	Snapshot.PendingTotalAssetCount = PendingTotalAssetCount;

	if (ActiveLoadHandle.IsValid())
	{
		Snapshot.CurrentLoadProgress = ActiveLoadHandle->GetLoadProgress();
	}
	else if (IsExperienceLoaded())
	{
		Snapshot.CurrentLoadProgress = 1.0f;
	}

	if (PendingPreloadHandle.IsValid())
	{
		Snapshot.PendingLoadProgress = PendingPreloadHandle->GetLoadProgress();
	}
	else if (LocalPreloadState == ETerExperiencePreloadState::Ready)
	{
		Snapshot.PendingLoadProgress = 1.0f;
	}

	Snapshot.CurrentLoadedAssetCount = FMath::RoundToInt(Snapshot.CurrentLoadProgress * Snapshot.CurrentTotalAssetCount);
	Snapshot.PendingLoadedAssetCount = FMath::RoundToInt(Snapshot.PendingLoadProgress * Snapshot.PendingTotalAssetCount);
	return Snapshot;
}

void UTerExperienceManagerComponent::BroadcastDebugStateChanged()
{
	OnDebugStateChangedEvent.Broadcast(GetDebugSnapshot());
}

void UTerExperienceManagerComponent::CollectExperienceAssetIds(const UTerExperienceDefinition* Experience, TSet<FPrimaryAssetId>& OutAssetIds) const
{
	if (!Experience)
	{
		return;
	}

	const FPrimaryAssetId ExperienceId = Experience->GetPrimaryAssetId();
	if (ExperienceId.IsValid())
	{
		OutAssetIds.Add(ExperienceId);
	}

	for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : Experience->ActionSets)
	{
		if (ActionSet)
		{
			const FPrimaryAssetId ActionSetId = ActionSet->GetPrimaryAssetId();
			if (ActionSetId.IsValid())
			{
				OutAssetIds.Add(ActionSetId);
			}
		}
	}

	for (const TObjectPtr<UTerGamePhaseDefinition>& PhaseDefinition : Experience->PhaseDefinitions)
	{
		if (PhaseDefinition)
		{
			const FPrimaryAssetId PhaseId = PhaseDefinition->GetPrimaryAssetId();
			if (PhaseId.IsValid())
			{
				OutAssetIds.Add(PhaseId);
			}
		}
	}
}

bool UTerExperienceManagerComponent::RequestPreloadExperience(FPrimaryAssetId ExperienceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		LastError = TEXT("Experience preload is server-authoritative.");
		BroadcastDebugStateChanged();
		return false;
	}

	if (!ExperienceId.IsValid())
	{
		LastError = TEXT("Experience preload requested with an invalid Primary Asset ID.");
		BroadcastDebugStateChanged();
		return false;
	}

	if (CurrentExperience && CurrentExperience->GetPrimaryAssetId() == ExperienceId)
	{
		LastError = TEXT("Requested Experience is already active.");
		BroadcastDebugStateChanged();
		return false;
	}

	PendingExperienceId = ExperienceId;
	PendingExperience = nullptr;
	PendingTotalAssetCount = 0;
	PendingPreloadHandle.Reset();
	bPendingPreloadReadyPending = false;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PendingPreloadDelayTimerHandle);
	}
	ServerPreloadState = ETerExperiencePreloadState::Loading;
	LastError.Empty();
	BeginPendingExperiencePreload();
	return true;
}

void UTerExperienceManagerComponent::BeginPendingExperiencePreload()
{
	if (!PendingExperienceId.IsValid())
	{
		return;
	}

	bPendingPreloadReadyPending = false;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PendingPreloadDelayTimerHandle);
	}

	LocalPreloadState = ETerExperiencePreloadState::Loading;
	BroadcastDebugStateChanged();

	UTerAssetManager& AssetManager = UTerAssetManager::Get();
	TArray<FName> BundlesToLoad;
	BundlesToLoad.Add(FTerBundles::Equipped);

	const ENetMode OwnerNetMode = GetOwner()->GetNetMode();
	const bool bLoadClient = GIsEditor || (OwnerNetMode != NM_DedicatedServer);
	const bool bLoadServer = GIsEditor || (OwnerNetMode != NM_Client);
	if (bLoadClient)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateClient);
	}
	if (bLoadServer)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateServer);
	}

	PendingPreloadHandle = AssetManager.LoadPrimaryAsset(
		PendingExperienceId,
		BundlesToLoad,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnPendingExperiencePrimaryLoaded),
		FStreamableManager::AsyncLoadHighPriority);

	if (!PendingPreloadHandle.IsValid() || PendingPreloadHandle->HasLoadCompleted())
	{
		OnPendingExperiencePrimaryLoaded();
	}
}

void UTerExperienceManagerComponent::OnPendingExperiencePrimaryLoaded()
{
	if (!PendingExperienceId.IsValid())
	{
		SetPendingPreloadFailed(TEXT("Pending Experience ID became invalid during preload."));
		return;
	}

	UTerAssetManager& AssetManager = UTerAssetManager::Get();
	const FSoftObjectPath AssetPath = AssetManager.GetPrimaryAssetPath(PendingExperienceId);
	const TSubclassOf<UTerExperienceDefinition> AssetClass = Cast<UClass>(AssetPath.ResolveObject());
	if (!AssetClass)
	{
		SetPendingPreloadFailed(FString::Printf(TEXT("Could not resolve pending Experience class %s."), *PendingExperienceId.ToString()));
		return;
	}

	PendingExperience = GetDefault<UTerExperienceDefinition>(AssetClass);
	if (!PendingExperience)
	{
		SetPendingPreloadFailed(TEXT("Pending Experience class returned a null CDO."));
		return;
	}

	TSet<FPrimaryAssetId> BundleAssetList;
	CollectExperienceAssetIds(PendingExperience, BundleAssetList);
	PendingTotalAssetCount = BundleAssetList.Num();

	TArray<FName> BundlesToLoad;
	BundlesToLoad.Add(FTerBundles::Equipped);
	const ENetMode OwnerNetMode = GetOwner()->GetNetMode();
	if (GIsEditor || OwnerNetMode != NM_DedicatedServer)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateClient);
	}
	if (GIsEditor || OwnerNetMode != NM_Client)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateServer);
	}

	TSharedPtr<FStreamableHandle> BundleLoadHandle = AssetManager.ChangeBundleStateForPrimaryAssets(
		BundleAssetList.Array(),
		BundlesToLoad,
		{},
		false,
		FStreamableDelegate(),
		FStreamableManager::AsyncLoadHighPriority);

	TArray<FSoftObjectPath> CameraAssetPaths;
	if (GIsEditor || OwnerNetMode != NM_DedicatedServer)
	{
		GetDefault<UTerCameraSettings>()->GetPreloadAssetPaths(CameraAssetPaths);
	}
	TSharedPtr<FStreamableHandle> CameraLoadHandle = nullptr;
	if (!CameraAssetPaths.IsEmpty())
	{
		CameraLoadHandle = AssetManager.LoadAssetList(CameraAssetPaths, FStreamableDelegate(),
			FStreamableManager::AsyncLoadHighPriority, TEXT("Experience camera preload"));
	}
	PendingTotalAssetCount += CameraAssetPaths.Num();
	PendingPreloadHandle = BundleLoadHandle.IsValid() && CameraLoadHandle.IsValid()
		? AssetManager.GetStreamableManager().CreateCombinedHandle({ BundleLoadHandle, CameraLoadHandle })
		: (BundleLoadHandle.IsValid() ? BundleLoadHandle : CameraLoadHandle);
	if (!PendingPreloadHandle.IsValid() || PendingPreloadHandle->HasLoadCompleted())
	{
		OnPendingExperienceAssetsLoaded();
	}
	else
	{
		PendingPreloadHandle->BindCompleteDelegate(
			FStreamableDelegate::CreateUObject(this, &ThisClass::OnPendingExperienceAssetsLoaded));
		BroadcastDebugStateChanged();
	}
}

void UTerExperienceManagerComponent::OnPendingExperienceAssetsLoaded()
{
	const float MinVisibleDelay = TerConsoleVariables::GetExperiencePreloadMinVisibleDelayDuration();
	if (MinVisibleDelay > 0.0f && GetWorld() && !bPendingPreloadReadyPending)
	{
		bPendingPreloadReadyPending = true;
		BroadcastDebugStateChanged();
		GetWorld()->GetTimerManager().SetTimer(
			PendingPreloadDelayTimerHandle,
			this,
			&ThisClass::CompletePendingPreload,
			MinVisibleDelay,
			false);
		return;
	}

	CompletePendingPreload();
}

void UTerExperienceManagerComponent::CompletePendingPreload()
{
	bPendingPreloadReadyPending = false;
	if (!PendingExperienceId.IsValid() || LocalPreloadState != ETerExperiencePreloadState::Loading)
	{
		return;
	}

	LocalPreloadState = ETerExperiencePreloadState::Ready;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ServerPreloadState = ETerExperiencePreloadState::Ready;
	}
	LastError.Empty();
	BroadcastDebugStateChanged();
}

void UTerExperienceManagerComponent::SetPendingPreloadFailed(const FString& Error)
{
	LocalPreloadState = ETerExperiencePreloadState::Failed;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ServerPreloadState = ETerExperiencePreloadState::Failed;
	}
	LastError = Error;
	UE_LOG(LogTerExperience, Error, TEXT("%s"), *Error);
	BroadcastDebugStateChanged();
}

void UTerExperienceManagerComponent::SetCurrentExperience(FPrimaryAssetId ExperienceId)
{
	check(ExperienceId.IsValid());
	check(CurrentExperience == nullptr);
	check(!LoadingExperienceId.IsValid());

	UTerAssetManager& AssetManager = UTerAssetManager::Get();
	ActiveLoadHandle.Reset();
	LoadingExperienceId = ExperienceId;
	LoadState = ETerExperienceLoadState::Loading;
	CurrentTotalAssetCount = 1;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(ExperienceDelayTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(NiagaraWarmupTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(PSOPrecacheTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(TextureStreamingTimerHandle);
	}
	bWaitingForTextureStreaming = false;
	ReleaseNiagaraWarmupComponents();
	bWaitingForExperiencePSOPrecache = false;
	PSOState = ETerExperiencePSOState::Disabled;
	RemainingPSOPrecompileCount = 0;
	LastError.Empty();
	ActiveLoadHandle = AssetManager.LoadPrimaryAsset(
		ExperienceId,
		{},
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnCurrentExperienceDefinitionLoaded, ExperienceId),
		FStreamableManager::AsyncLoadHighPriority);
	BroadcastDebugStateChanged();
	if (!ActiveLoadHandle.IsValid() || ActiveLoadHandle->HasLoadCompleted())
	{
		OnCurrentExperienceDefinitionLoaded(ExperienceId);
	}
}

void UTerExperienceManagerComponent::OnCurrentExperienceDefinitionLoaded(const FPrimaryAssetId ExperienceId)
{
	if (LoadingExperienceId != ExperienceId) { return; }

	UTerAssetManager& AssetManager = UTerAssetManager::Get();
	const FSoftObjectPath AssetPath = AssetManager.GetPrimaryAssetPath(ExperienceId);
	const TSubclassOf<UTerExperienceDefinition> AssetClass = Cast<UClass>(AssetPath.ResolveObject());
	checkf(AssetClass, TEXT("Could not asynchronously load Experience class %s."), *ExperienceId.ToString());
	CurrentExperience = GetDefault<UTerExperienceDefinition>(AssetClass);
	check(CurrentExperience != nullptr);

	LoadingExperienceId = FPrimaryAssetId();
	ActiveLoadHandle.Reset();
	LoadState = ETerExperienceLoadState::Unloaded;
	StartExperienceLoad();
}

void UTerExperienceManagerComponent::CallOrRegister_OnExperienceLoaded_HighPriority(FOnTerExperienceLoaded::FDelegate&& Delegate)
{
	if (IsExperienceLoaded())
	{
		Delegate.Execute(CurrentExperience);
	}
	else
	{
		OnExperienceLoaded_HighPriority.Add(MoveTemp(Delegate));
	}
}

void UTerExperienceManagerComponent::CallOrRegister_OnExperienceLoaded(FOnTerExperienceLoaded::FDelegate&& Delegate)
{
	if (IsExperienceLoaded())
	{
		Delegate.Execute(CurrentExperience);
	}
	else
	{
		OnExperienceLoaded.Add(MoveTemp(Delegate));
	}
}

void UTerExperienceManagerComponent::CallOrRegister_OnExperienceLoaded_LowPriority(FOnTerExperienceLoaded::FDelegate&& Delegate)
{
	if (IsExperienceLoaded())
	{
		Delegate.Execute(CurrentExperience);
	}
	else
	{
		OnExperienceLoaded_LowPriority.Add(MoveTemp(Delegate));
	}
}

const UTerExperienceDefinition* UTerExperienceManagerComponent::GetCurrentExperienceChecked() const
{
	check(LoadState == ETerExperienceLoadState::Loaded);
	check(CurrentExperience != nullptr);
	return CurrentExperience;
}

bool UTerExperienceManagerComponent::IsExperienceLoaded() const
{
	return (LoadState == ETerExperienceLoadState::Loaded) && (CurrentExperience != nullptr);
}

void UTerExperienceManagerComponent::OnRep_CurrentExperience()
{
	LoadingExperienceId = FPrimaryAssetId();
	ActiveLoadHandle.Reset();
	CurrentTotalAssetCount = 0;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(ExperienceDelayTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(NiagaraWarmupTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(PSOPrecacheTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(TextureStreamingTimerHandle);
	}
	ReleaseNiagaraWarmupComponents();
	bWaitingForExperiencePSOPrecache = false;
	bWaitingForTextureStreaming = false;
	PSOState = ETerExperiencePSOState::Disabled;
	RemainingPSOPrecompileCount = 0;
	LoadState = ETerExperienceLoadState::Unloaded;
	LastError.Empty();
	BroadcastDebugStateChanged();
	StartExperienceLoad();
}

void UTerExperienceManagerComponent::OnRep_PendingExperienceId()
{
	if (PendingExperienceId.IsValid())
	{
		BeginPendingExperiencePreload();
	}
	else
	{
		PendingExperience = nullptr;
		PendingPreloadHandle.Reset();
		PendingTotalAssetCount = 0;
		bPendingPreloadReadyPending = false;
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearTimer(PendingPreloadDelayTimerHandle);
		}
		LocalPreloadState = ETerExperiencePreloadState::None;
		BroadcastDebugStateChanged();
	}
}

void UTerExperienceManagerComponent::StartExperienceLoad()
{
	check(CurrentExperience != nullptr);
	check(LoadState == ETerExperienceLoadState::Unloaded);

	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: StartExperienceLoad(CurrentExperience = %s, %s)"),
		*CurrentExperience->GetPrimaryAssetId().ToString(),
		*GetClientServerContextString(this));

	LoadState = ETerExperienceLoadState::Loading;
	CurrentTotalAssetCount = 0;
	BeginExperiencePSOPhase();
	BroadcastDebugStateChanged();

	UTerAssetManager& AssetManager = UTerAssetManager::Get();

	TSet<FPrimaryAssetId> BundleAssetList;
	TSet<FSoftObjectPath> RawAssetList;

	BundleAssetList.Add(CurrentExperience->GetPrimaryAssetId());
	for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : CurrentExperience->ActionSets)
	{
		if (ActionSet != nullptr)
		{
			BundleAssetList.Add(ActionSet->GetPrimaryAssetId());
		}
	}
	for (const TObjectPtr<UTerGamePhaseDefinition>& PhaseDefinition : CurrentExperience->PhaseDefinitions)
	{
		if (PhaseDefinition != nullptr)
		{
			const FPrimaryAssetId PhaseAssetId = PhaseDefinition->GetPrimaryAssetId();
			if (PhaseAssetId.IsValid())
			{
				BundleAssetList.Add(PhaseAssetId);
			}
		}
	}

	TArray<FName> BundlesToLoad;
	BundlesToLoad.Add(FTerBundles::Equipped);

	const ENetMode OwnerNetMode = GetOwner()->GetNetMode();
	const bool bLoadClient = GIsEditor || (OwnerNetMode != NM_DedicatedServer);
	const bool bLoadServer = GIsEditor || (OwnerNetMode != NM_Client);
	if (bLoadClient)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateClient);
		TArray<FSoftObjectPath> CameraAssetPaths;
		GetDefault<UTerCameraSettings>()->GetPreloadAssetPaths(CameraAssetPaths);
		for (const FSoftObjectPath& Path : CameraAssetPaths)
		{
			RawAssetList.Add(Path);
		}
	}
	if (bLoadServer)
	{
		BundlesToLoad.Add(UGameFeaturesSubsystemSettings::LoadStateServer);
	}

	TSharedPtr<FStreamableHandle> BundleLoadHandle = nullptr;
	if (BundleAssetList.Num() > 0)
	{
		BundleLoadHandle = AssetManager.ChangeBundleStateForPrimaryAssets(BundleAssetList.Array(), BundlesToLoad, {}, false, FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
	}

	TSharedPtr<FStreamableHandle> RawLoadHandle = nullptr;
	if (RawAssetList.Num() > 0)
	{
		RawLoadHandle = AssetManager.LoadAssetList(RawAssetList.Array(), FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority, TEXT("StartExperienceLoad()"));
	}

	ActiveLoadHandle.Reset();
	if (BundleLoadHandle.IsValid() && RawLoadHandle.IsValid())
	{
		ActiveLoadHandle = AssetManager.GetStreamableManager().CreateCombinedHandle({ BundleLoadHandle, RawLoadHandle });
	}
	else
	{
		ActiveLoadHandle = BundleLoadHandle.IsValid() ? BundleLoadHandle : RawLoadHandle;
	}

	CurrentTotalAssetCount = BundleAssetList.Num() + RawAssetList.Num();
	FStreamableDelegate OnAssetsLoadedDelegate = FStreamableDelegate::CreateUObject(this, &ThisClass::OnExperienceLoadComplete);
	if (!ActiveLoadHandle.IsValid() || ActiveLoadHandle->HasLoadCompleted())
	{
		FStreamableHandle::ExecuteDelegate(OnAssetsLoadedDelegate);
	}
	else
	{
		ActiveLoadHandle->BindCompleteDelegate(OnAssetsLoadedDelegate);
		ActiveLoadHandle->BindCancelDelegate(FStreamableDelegate::CreateLambda([OnAssetsLoadedDelegate]()
			{
				OnAssetsLoadedDelegate.ExecuteIfBound();
			}));
	}

	BroadcastDebugStateChanged();
}

void UTerExperienceManagerComponent::OnExperienceLoadComplete()
{
	check(LoadState == ETerExperienceLoadState::Loading);
	check(CurrentExperience != nullptr);

	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: OnExperienceLoadComplete(CurrentExperience = %s, %s)"),
		*CurrentExperience->GetPrimaryAssetId().ToString(),
		*GetClientServerContextString(this));

	GameFeaturePluginURLs.Reset();

	auto CollectGameFeaturePluginURLs = [This=this](const UPrimaryDataAsset* Context, const TArray<FString>& FeaturePluginList)
	{
		for (const FString& PluginName : FeaturePluginList)
		{
			FString PluginURL;
			if (UGameFeaturesSubsystem::Get().GetPluginURLByName(PluginName, /*out*/ PluginURL))
			{
				This->GameFeaturePluginURLs.AddUnique(PluginURL);
			}
			else
			{
				ensureMsgf(false, TEXT("OnExperienceLoadComplete failed to find plugin URL from PluginName %s for experience %s - fix data, ignoring for this run"), *PluginName, *Context->GetPrimaryAssetId().ToString());
			}
		}
	};

	CollectGameFeaturePluginURLs(CurrentExperience, CurrentExperience->GameFeaturesToEnable);
	for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : CurrentExperience->ActionSets)
	{
		if (ActionSet != nullptr)
		{
			CollectGameFeaturePluginURLs(ActionSet, ActionSet->GameFeaturesToEnable);
		}
	}

	NumGameFeaturePluginsLoading = GameFeaturePluginURLs.Num();
	if (NumGameFeaturePluginsLoading > 0)
	{
		LoadState = ETerExperienceLoadState::LoadingGameFeatures;
		BroadcastDebugStateChanged();
		for (const FString& PluginURL : GameFeaturePluginURLs)
		{
			UTerExperienceManager::NotifyOfPluginActivation(PluginURL);
			UGameFeaturesSubsystem::Get().LoadAndActivateGameFeaturePlugin(PluginURL, FGameFeaturePluginLoadComplete::CreateUObject(this, &ThisClass::OnGameFeaturePluginLoadComplete));
		}
	}
	else
	{
		OnExperienceFullLoadCompleted();
	}
}

void UTerExperienceManagerComponent::OnGameFeaturePluginLoadComplete(const UE::GameFeatures::FResult& Result)
{
	NumGameFeaturePluginsLoading--;

	if (NumGameFeaturePluginsLoading == 0)
	{
		OnExperienceFullLoadCompleted();
	}
}

void UTerExperienceManagerComponent::OnExperienceFullLoadCompleted()
{
	check(LoadState != ETerExperienceLoadState::Loaded);

	if (LoadState != ETerExperienceLoadState::LoadingChaosTestingDelay)
	{
		const float DelaySecs = FMath::Max(
			TerConsoleVariables::GetExperienceLoadDelayDuration(),
			TerConsoleVariables::GetExperienceMinVisibleDelayDuration());
		if (DelaySecs > 0.0f)
		{
			FTimerHandle DummyHandle;

			LoadState = ETerExperienceLoadState::LoadingChaosTestingDelay;
			BroadcastDebugStateChanged();
			GetWorld()->GetTimerManager().SetTimer(DummyHandle, this, &ThisClass::OnExperienceFullLoadCompleted, DelaySecs, false);
			return;
		}
	}

	LoadState = ETerExperienceLoadState::ExecutingActions;
	BroadcastDebugStateChanged();

	FGameFeatureActivatingContext Context;
	const FWorldContext* ExistingWorldContext = GEngine->GetWorldContextFromWorld(GetWorld());
	if (ExistingWorldContext)
	{
		Context.SetRequiredWorldContextHandle(ExistingWorldContext->ContextHandle);
	}

	ActionActivationBarrier = MakeShared<FTerExperienceActionActivationBarrier>(FSimpleDelegate::CreateWeakLambda(this,
		[this]()
		{
			if (LoadState != ETerExperienceLoadState::ExecutingActions) { return; }
			ActionActivationBarrier.Reset();
			BeginNiagaraWarmup();
		}));
	const TSharedRef<FTerExperienceActionActivationBarrier> Barrier = ActionActivationBarrier.ToSharedRef();
	auto ActivateListOfActions = [&Context, &Barrier](const TArray<UGameFeatureAction*>& ActionList)
	{
		for (UGameFeatureAction* Action : ActionList)
		{
			if (Action != nullptr)
			{
				Action->OnGameFeatureRegistering();
				Action->OnGameFeatureLoading();
				if (UTerExperienceActionAsync* AsyncAction = Cast<UTerExperienceActionAsync>(Action))
				{
					AsyncAction->OnGameFeatureActivatingAsync(Context, Barrier->AddPendingAction());
				}
				else
				{
					Action->OnGameFeatureActivating(Context);
				}
			}
		}
	};

	ActivateListOfActions(CurrentExperience->Actions);
	for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : CurrentExperience->ActionSets)
	{
		if (ActionSet != nullptr)
		{
			ActivateListOfActions(ActionSet->Actions);
		}
	}

	Barrier->Seal();
}

void UTerExperienceManagerComponent::BeginExperiencePSOPhase()
{
	check(CurrentExperience != nullptr);

	ActivePSOUsageMask = 0;
	RemainingPSOPrecompileCount = 0;
	bWaitingForExperiencePSOPrecache = false;
	if (GetOwner()->GetNetMode() == NM_DedicatedServer)
	{
		PSOState = ETerExperiencePSOState::Disabled;
		return;
	}

	if (CurrentExperience->PSOUsageMask > 0)
	{
		ActivePSOUsageMask = static_cast<uint64>(CurrentExperience->PSOUsageMask);
		PSOState = ETerExperiencePSOState::ProfileSelected;
		const bool bMaskChanged = FShaderPipelineCache::SetGameUsageMaskWithComparison(ActivePSOUsageMask, &TerConsoleVariables::DoesPSOMatchActiveExperience);
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Selected PSO profile %s (Mask=%llu, Changed=%s)."),
			*CurrentExperience->PSOProfileTag.ToString(), ActivePSOUsageMask, bMaskChanged ? TEXT("true") : TEXT("false"));
	}
	else
	{
		PSOState = ETerExperiencePSOState::Precaching;
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Runtime PSO precaching enabled without a GameUsageMask."));
	}

	FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Fast);
	FShaderPipelineCache::ResumeBatching();
}

void UTerExperienceManagerComponent::BeginNiagaraWarmup()
{
	check(LoadState == ETerExperienceLoadState::ExecutingActions);
	check(CurrentExperience != nullptr);

	LoadState = ETerExperienceLoadState::WarmingUp;
	BroadcastDebugStateChanged();
	if (GetOwner()->GetNetMode() == NM_DedicatedServer)
	{
		FinishNiagaraWarmup();
		return;
	}

	TArray<UNiagaraSystem*> SystemsToWarmup;
	auto AddLoadedSystems = [&SystemsToWarmup](const TArray<TSoftObjectPtr<UNiagaraSystem>>& Systems)
	{
		for (const TSoftObjectPtr<UNiagaraSystem>& System : Systems)
		{
			if (UNiagaraSystem* LoadedSystem = System.Get())
			{
				SystemsToWarmup.AddUnique(LoadedSystem);
			}
		}
	};
	AddLoadedSystems(CurrentExperience->NiagaraWarmupSystems);
	for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : CurrentExperience->ActionSets)
	{
		if (ActionSet != nullptr)
		{
			AddLoadedSystems(ActionSet->NiagaraWarmupSystems);
		}
	}
	const int32 NumListedSystems = SystemsToWarmup.Num();
	CollectAnimationNiagaraSystems(SystemsToWarmup);

	for (UNiagaraSystem* System : SystemsToWarmup)
	{
		if (UNiagaraComponent* WarmupComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(), System, FVector::ZeroVector, FRotator::ZeroRotator, FVector::OneVector,
			false, true, ENCPoolMethod::None, false))
		{
			NiagaraWarmupComponents.Add(WarmupComponent);
		}
	}

	if (NiagaraWarmupComponents.IsEmpty())
	{
		FinishNiagaraWarmup();
		return;
	}

	NiagaraWarmupSystems.Reset();
	NiagaraWarmupSystems.Append(SystemsToWarmup);
	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Starting Niagara warmup (%d systems: %d listed, %d from animation notifies)."),
		NiagaraWarmupComponents.Num(), NumListedSystems, SystemsToWarmup.Num() - NumListedSystems);
	for (const UNiagaraSystem* System : SystemsToWarmup)
	{
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE:   Niagara warmup system %s"), *GetNameSafe(System));
	}
	NiagaraWarmupStartTime = FPlatformTime::Seconds();
	PollNiagaraWarmup();
}

void UTerExperienceManagerComponent::PollNiagaraWarmup()
{
	if (LoadState != ETerExperienceLoadState::WarmingUp)
	{
		return;
	}

	int32 NotReadyCount = 0;
	for (UNiagaraSystem* System : NiagaraWarmupSystems)
	{
		if (System == nullptr)
		{
			continue;
		}
#if WITH_EDITORONLY_DATA
		// In the editor, systems compile on first use; drive pending compiles (including GPU shaders) to completion.
		if (System->HasOutstandingCompilationRequests(true))
		{
			System->PollForCompilationComplete();
			if (System->HasOutstandingCompilationRequests(true))
			{
				++NotReadyCount;
				continue;
			}
		}
#endif
		if (!System->IsReadyToRun())
		{
			++NotReadyCount;
		}
	}
	RemainingNiagaraWarmupCount = NotReadyCount;
	BroadcastDebugStateChanged();

	const double ElapsedSeconds = FPlatformTime::Seconds() - NiagaraWarmupStartTime;
	const bool bWarmupSettled = ElapsedSeconds >= TerConsoleVariables::NiagaraWarmupDuration && NotReadyCount == 0;
	if (bWarmupSettled || ElapsedSeconds >= TerConsoleVariables::NiagaraWarmupTimeout)
	{
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Niagara warmup finished in %.2f seconds (%d of %d systems not ready)."),
			ElapsedSeconds, NotReadyCount, NiagaraWarmupSystems.Num());
		FinishNiagaraWarmup();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(NiagaraWarmupTimerHandle, this, &ThisClass::PollNiagaraWarmup,
		TerConsoleVariables::PSOPrecachePollIntervalSeconds, false);
}

void UTerExperienceManagerComponent::FinishNiagaraWarmup()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(NiagaraWarmupTimerHandle);
	}
	NiagaraWarmupSystems.Reset();
	RemainingNiagaraWarmupCount = 0;
	BeginExperiencePSOPrecacheWait();
}

void UTerExperienceManagerComponent::CollectAnimationNiagaraSystems(TArray<UNiagaraSystem*>& OutSystems) const
{
	// Animations referenced by the loaded pawn/ability data are already resident; their notifies spawn Niagara on first use.
	// Read any UNiagaraSystem property so both engine and project notify classes are covered.
	for (TObjectIterator<UAnimSequenceBase> It; It; ++It)
	{
		const UAnimSequenceBase* Animation = *It;
		if (!IsValid(Animation) || Animation->HasAnyFlags(RF_ClassDefaultObject))
		{
			continue;
		}

		for (const FAnimNotifyEvent& NotifyEvent : Animation->Notifies)
		{
			const UObject* NotifyObject = NotifyEvent.Notify.Get();
			if (NotifyObject == nullptr)
			{
				NotifyObject = NotifyEvent.NotifyStateClass.Get();
			}
			if (NotifyObject == nullptr)
			{
				continue;
			}

			for (TFieldIterator<FObjectPropertyBase> PropertyIt(NotifyObject->GetClass()); PropertyIt; ++PropertyIt)
			{
				if (PropertyIt->PropertyClass && PropertyIt->PropertyClass->IsChildOf(UNiagaraSystem::StaticClass()))
				{
					if (UNiagaraSystem* System = Cast<UNiagaraSystem>(PropertyIt->GetObjectPropertyValue_InContainer(NotifyObject)))
					{
						OutSystems.AddUnique(System);
					}
				}
			}
		}
	}
}

void UTerExperienceManagerComponent::BeginExperiencePSOPrecacheWait()
{
	check(LoadState == ETerExperienceLoadState::WarmingUp);
	if (GetOwner()->GetNetMode() == NM_DedicatedServer || PSOState == ETerExperiencePSOState::Disabled)
	{
		FinishExperiencePSOPrecache();
		return;
	}

	bWaitingForExperiencePSOPrecache = true;
	PSOState = ETerExperiencePSOState::WaitingForPSO;
	PeakPSOPrecompileCount = 0;
	PSOPrecacheLastPendingFrame = GFrameCounter;
	PSOPrecacheWaitStartTime = FPlatformTime::Seconds();
	BeginRenderWarmup();
	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: PSO wait started for %s (Editor=%s, RuntimeEnabled=%s)."),
		*CurrentExperience->GetPrimaryAssetId().ToString(), GIsEditor ? TEXT("true") : TEXT("false"),
		PipelineStateCache::IsPSOPrecachingEnabled() ? TEXT("true") : TEXT("false"));
	PollExperiencePSOPrecache();
}

void UTerExperienceManagerComponent::BeginRenderWarmup()
{
	ReleaseRenderWarmup();
	// These assets/templates are already resident through the Experience preload handles.
	// Reading their authored references avoids a separate, easily outdated warmup asset list.
	for (TObjectIterator<UTerCharacterMovementProfile> It; It; ++It)
	{
		if (!It->IsTemplate() && It->JustDodgeMaterial)
		{
			EffectWarmupMaterials.AddUnique(It->JustDodgeMaterial);
		}
	}
	for (TObjectIterator<UTerScanComponent> It; It; ++It)
	{
		if (It->IsTemplate() || It->GetWorld() == GetWorld())
		{
			It->CollectRenderWarmup(GetOwner(), EffectWarmupComponents, EffectWarmupMaterials);
		}
	}
	UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Effect render warmup collected %d materials and %d scan mesh combinations."),
		EffectWarmupMaterials.Num(), EffectWarmupComponents.Num());
}

bool UTerExperienceManagerComponent::PollRenderWarmup()
{
	if (!bRenderWarmupRequested)
	{
		// Editor shader compilation can outlive async asset loading. Request PSOs only from final shaders.
		for (UMaterialInterface* Material : EffectWarmupMaterials)
		{
			if (Material->IsCompiling()) return false;
		}
		for (UMaterialInterface* Material : EffectWarmupMaterials)
		{
			if (Material->IsPostProcessMaterial())
			{
				EffectWarmupEvents.Append(Material->PrecachePSOs(&FLocalVertexFactory::StaticType, FPSOPrecacheParams()));
			}
		}
		for (UStaticMeshComponent* Component : EffectWarmupComponents)
		{
			Component->PrecachePSOs();
		}
		bRenderWarmupRequested = true;
	}
	for (const FGraphEventRef& Event : EffectWarmupEvents)
	{
		if (Event.IsValid() && !Event->IsComplete()) return false;
	}
	return true;
}

void UTerExperienceManagerComponent::ReleaseRenderWarmup()
{
	for (UStaticMeshComponent* Component : EffectWarmupComponents)
	{
		if (IsValid(Component)) Component->DestroyComponent();
	}
	EffectWarmupComponents.Reset();
	EffectWarmupMaterials.Reset();
	EffectWarmupEvents.Reset();
	bRenderWarmupRequested = false;
}

void UTerExperienceManagerComponent::PollExperiencePSOPrecache()
{
	if (LoadState != ETerExperienceLoadState::WarmingUp)
	{
		return;
	}

	const bool bEffectsReady = PollRenderWarmup();
	RemainingPSOPrecompileCount = FShaderPipelineCache::NumPrecompilesRemaining();
	const uint32 RuntimeRequestCount = PipelineStateCache::NumActivePrecacheRequests();
	int32 PendingComponentCount = 0;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		// Component job events include background collection, before RHI requests enter the global queue.
		if (It->GetWorld() == GetWorld() && It->IsRegistered() && It->IsPSOPrecaching())
		{
			++PendingComponentCount;
		}
	}
	PeakPSOPrecompileCount = FMath::Max(PeakPSOPrecompileCount, RemainingPSOPrecompileCount);
	if (!bEffectsReady || RemainingPSOPrecompileCount > 0 || RuntimeRequestCount > 0 || PendingComponentCount > 0)
	{
		PSOPrecacheLastPendingFrame = GFrameCounter;
	}
	BroadcastDebugStateChanged();
	if (bEffectsReady && RemainingPSOPrecompileCount == 0 && RuntimeRequestCount == 0 && PendingComponentCount == 0
		&& GFrameCounter - PSOPrecacheLastPendingFrame >= TerConsoleVariables::PSOPrecacheQuietFrames)
	{
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: PSO wait Ready for %s in %.2f seconds (TotalRemaining=%u, RuntimeRemaining=%u, PendingComponents=%d, PeakQueued=%u, QuietFrames=%llu)."),
			*CurrentExperience->GetPrimaryAssetId().ToString(), FPlatformTime::Seconds() - PSOPrecacheWaitStartTime,
			RemainingPSOPrecompileCount, RuntimeRequestCount, PendingComponentCount, PeakPSOPrecompileCount,
			GFrameCounter - PSOPrecacheLastPendingFrame);
#if PSO_PRECACHING_VALIDATE
		if (PSOCollectorStats::IsPrecachingValidationEnabled())
		{
			const PSOCollectorStats::FPrecacheStats& Stats = PSOCollectorStats::GetFullPSOPrecacheStatsCollector().GetStats();
			UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Full PSO validation totals at gate (Hit=%llu, Miss=%llu, TooLate=%llu, Untracked=%llu)."),
				Stats.HitData.GetTotalCount(), Stats.MissData.GetTotalCount(), Stats.TooLateData.GetTotalCount(), Stats.UntrackedData.GetTotalCount());
		}
#endif
		if (UGameInstance* GameInstance = GetWorld()->GetGameInstance())
		{
			if (UTerPSOPrecacheSubsystem* PSOPrecacheSubsystem = GameInstance->GetSubsystem<UTerPSOPrecacheSubsystem>())
			{
				PSOPrecacheSubsystem->MarkInitialRuntimePSOPrecacheComplete();
			}
		}
		FinishExperiencePSOPrecache();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(PSOPrecacheTimerHandle, this, &ThisClass::PollExperiencePSOPrecache,
		TerConsoleVariables::PSOPrecachePollIntervalSeconds, false);
}

void UTerExperienceManagerComponent::FinishExperiencePSOPrecache()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PSOPrecacheTimerHandle);
	}
	bWaitingForExperiencePSOPrecache = false;
	RemainingPSOPrecompileCount = 0;
	if (PSOState != ETerExperiencePSOState::Disabled)
	{
		PSOState = ETerExperiencePSOState::WarmupComplete;
		FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Background);
	}
	ReleaseNiagaraWarmupComponents();
	BeginTextureStreamingWait();
}

void UTerExperienceManagerComponent::BeginTextureStreamingWait()
{
	check(LoadState == ETerExperienceLoadState::WarmingUp);
	if (GetOwner()->GetNetMode() == NM_DedicatedServer
		|| TerConsoleVariables::TextureStreamingTimeout <= 0.0f
		|| !IStreamingManager::Get().IsTextureStreamingEnabled())
	{
		CompleteExperienceLoad();
		return;
	}

	// The loading screen disables world rendering, so the streamer gets no views unless we feed it the local player views.
	bWaitingForTextureStreaming = true;
	TextureStreamingWaitStartTime = FPlatformTime::Seconds();
	TextureStreamingLastProgressTime = TextureStreamingWaitStartTime;
	LastTextureInFlightCount = -1;
	PollTextureStreamingWait();
}

void UTerExperienceManagerComponent::PollTextureStreamingWait()
{
	if (LoadState != ETerExperienceLoadState::WarmingUp)
	{
		return;
	}

	IStreamingManager& StreamingManager = IStreamingManager::Get();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PlayerController = It->Get();
		if (PlayerController && PlayerController->IsLocalController())
		{
			FVector ViewLocation;
			FRotator ViewRotation;
			PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
			StreamingManager.AddViewLocation(ViewLocation, 1.0f, false, TerConsoleVariables::PSOPrecachePollIntervalSeconds * 4.0f);
		}
	}

	// GetNumWantingResources is not implemented by the render asset streamer, so count in-flight mip requests instead.
	// A tiny time limit makes this a non-blocking query (at most one flush).
	const int32 InFlightRequestCount = StreamingManager.BlockTillAllRequestsFinished(0.001f);
	int32 CompilingTextureCount = 0;
#if WITH_EDITOR
	// In the editor, textures not yet in the DDC are built on demand and cannot stream until that finishes.
	CompilingTextureCount = FTextureCompilingManager::Get().GetNumRemainingTextures();
#endif
	RemainingTextureStreamingCount = InFlightRequestCount + CompilingTextureCount;
	BroadcastDebugStateChanged();

	// Progress means a new lowest in-flight count; the count can oscillate while a few requests never settle.
	const double NowSeconds = FPlatformTime::Seconds();
	if (LastTextureInFlightCount < 0 || InFlightRequestCount < LastTextureInFlightCount)
	{
		LastTextureInFlightCount = InFlightRequestCount;
		TextureStreamingLastProgressTime = NowSeconds;
	}

	const double ElapsedSeconds = NowSeconds - TextureStreamingWaitStartTime;
	const bool bStalled = CompilingTextureCount == 0 && NowSeconds - TextureStreamingLastProgressTime >= TerConsoleVariables::TextureStreamingStallSeconds;
	const bool bStreamingSettled = ElapsedSeconds >= TerConsoleVariables::TextureStreamingMinWaitSeconds && (RemainingTextureStreamingCount == 0 || bStalled);
	if (bStreamingSettled || ElapsedSeconds >= TerConsoleVariables::TextureStreamingTimeout)
	{
		const TCHAR* Result = RemainingTextureStreamingCount == 0 ? TEXT("Ready") :
			(bStreamingSettled ? TEXT("Stalled") : TEXT("Timeout"));
		UE_LOG(LogTerExperience, Log, TEXT("EXPERIENCE: Texture streaming wait %s in %.2f seconds (%d requests in flight, %d textures compiling)."),
			Result, ElapsedSeconds, InFlightRequestCount, CompilingTextureCount);
		FinishTextureStreamingWait();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(TextureStreamingTimerHandle, this, &ThisClass::PollTextureStreamingWait,
		TerConsoleVariables::PSOPrecachePollIntervalSeconds, false);
}

void UTerExperienceManagerComponent::FinishTextureStreamingWait()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(TextureStreamingTimerHandle);
	}
	bWaitingForTextureStreaming = false;
	RemainingTextureStreamingCount = 0;
	CompleteExperienceLoad();
}

void UTerExperienceManagerComponent::ReleaseNiagaraWarmupComponents()
{
	ReleaseRenderWarmup();
	for (UNiagaraComponent* WarmupComponent : NiagaraWarmupComponents)
	{
		if (WarmupComponent != nullptr)
		{
			WarmupComponent->DeactivateImmediate();
			WarmupComponent->DestroyComponent();
		}
	}
	NiagaraWarmupComponents.Reset();
	NiagaraWarmupSystems.Reset();
}

void UTerExperienceManagerComponent::CompleteExperienceLoad()
{
	check(CurrentExperience != nullptr);
	check(LoadState == ETerExperienceLoadState::WarmingUp || LoadState == ETerExperienceLoadState::ExecutingActions);

	LoadState = ETerExperienceLoadState::Loaded;
	if (PSOState == ETerExperiencePSOState::WarmupComplete)
	{
		PSOState = ETerExperiencePSOState::Completed;
	}
	BroadcastDebugStateChanged();

	OnExperienceLoaded_HighPriority.Broadcast(CurrentExperience);
	OnExperienceLoaded_HighPriority.Clear();
	OnExperienceLoaded.Broadcast(CurrentExperience);
	OnExperienceLoaded.Clear();
	OnExperienceLoaded_LowPriority.Broadcast(CurrentExperience);
	OnExperienceLoaded_LowPriority.Clear();
}

void UTerExperienceManagerComponent::OnActionDeactivationCompleted()
{
	check(IsInGameThread());
	++NumObservedPausers;

	if (NumObservedPausers == NumExpectedPausers)
	{
		OnAllActionsDeactivated();
	}
}

void UTerExperienceManagerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, CurrentExperience);
	DOREPLIFETIME(ThisClass, PendingExperienceId);
	DOREPLIFETIME(ThisClass, ServerPreloadState);
}

void UTerExperienceManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LoadingExperienceId = FPrimaryAssetId();
	ActionActivationBarrier.Reset();
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(ExperienceDelayTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(PendingPreloadDelayTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(NiagaraWarmupTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(PSOPrecacheTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(TextureStreamingTimerHandle);
	}
	ReleaseNiagaraWarmupComponents();
	bPendingPreloadReadyPending = false;

	Super::EndPlay(EndPlayReason);

	for (const FString& PluginURL : GameFeaturePluginURLs)
	{
		if (UTerExperienceManager::RequestToDeactivatePlugin(PluginURL))
		{
			UGameFeaturesSubsystem::Get().DeactivateGameFeaturePlugin(PluginURL);
		}
	}

	if (LoadState == ETerExperienceLoadState::Loaded
		|| LoadState == ETerExperienceLoadState::ExecutingActions
		|| LoadState == ETerExperienceLoadState::WarmingUp)
	{
		LoadState = ETerExperienceLoadState::Deactivating;
		NumExpectedPausers = INDEX_NONE;
		NumObservedPausers = 0;

		FGameFeatureDeactivatingContext Context(TEXT(""), [this](FStringView) { this->OnActionDeactivationCompleted(); });

		const FWorldContext* ExistingWorldContext = GEngine->GetWorldContextFromWorld(GetWorld());
		if (ExistingWorldContext)
		{
			Context.SetRequiredWorldContextHandle(ExistingWorldContext->ContextHandle);
		}

		auto DeactivateListOfActions = [&Context](const TArray<UGameFeatureAction*>& ActionList)
		{
			for (UGameFeatureAction* Action : ActionList)
			{
				if (Action)
				{
					Action->OnGameFeatureDeactivating(Context);
					Action->OnGameFeatureUnregistering();
				}
			}
		};

		DeactivateListOfActions(CurrentExperience->Actions);
		for (const TObjectPtr<UTerExperienceActionSet>& ActionSet : CurrentExperience->ActionSets)
		{
			if (ActionSet != nullptr)
			{
				DeactivateListOfActions(ActionSet->Actions);
			}
		}

		NumExpectedPausers = Context.GetNumPausers();

		if (NumExpectedPausers > 0)
		{
			UE_LOG(LogTerExperience, Error, TEXT("Actions that have asynchronous deactivation aren't fully supported yet in Ter experiences"));
		}

		if (NumExpectedPausers == NumObservedPausers)
		{
			OnAllActionsDeactivated();
		}
	}
}

bool UTerExperienceManagerComponent::ShouldShowLoadingScreen(FString& OutReason) const
{
	if (LoadState == ETerExperienceLoadState::WarmingUp)
	{
		if (bWaitingForTextureStreaming)
		{
			OutReason = FString::Printf(TEXT("Streaming textures (%d remaining)"), RemainingTextureStreamingCount);
		}
		else if (bWaitingForExperiencePSOPrecache)
		{
			OutReason = FString::Printf(TEXT("Precaching shader pipelines (%u remaining)"), RemainingPSOPrecompileCount);
		}
		else
		{
			OutReason = FString::Printf(TEXT("Warming Niagara systems (%d remaining)"), RemainingNiagaraWarmupCount);
		}
		return true;
	}

	if (LoadState != ETerExperienceLoadState::Loaded)
	{
		switch (LoadState)
		{
		case ETerExperienceLoadState::Loading: OutReason = TEXT("Loading Experience assets"); break;
		case ETerExperienceLoadState::LoadingGameFeatures: OutReason = TEXT("Loading Experience game features"); break;
		case ETerExperienceLoadState::ExecutingActions: OutReason = TEXT("Applying Experience actions"); break;
		default: OutReason = TEXT("Experience still loading"); break;
		}
		return true;
	}
	else
	{
		return false;
	}
}

void UTerExperienceManagerComponent::OnAllActionsDeactivated()
{
	LoadState = ETerExperienceLoadState::Unloaded;
	CurrentExperience = nullptr;
	LoadingExperienceId = FPrimaryAssetId();
	ActiveLoadHandle.Reset();
	CurrentTotalAssetCount = 0;
	BroadcastDebugStateChanged();
}
