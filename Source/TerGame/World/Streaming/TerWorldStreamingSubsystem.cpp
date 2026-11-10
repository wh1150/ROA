#include "World/Streaming/TerWorldStreamingSubsystem.h"

#include "Components/SceneComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LevelStreaming.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameModes/TerGameMode.h"
#include "HAL/PlatformTime.h"
#include "TerLogChannels.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"

namespace TerWorldStreamingSubsystemPrivate
{
	constexpr double SettlementTimeoutSeconds = 60.0;

	AActor* FindRegisteredParticipant(ULevel* Level)
	{
		if (!Level)
		{
			return nullptr;
		}
		for (AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor) && (Actor->IsA<ATerEnemySpawner>()
				|| Actor->FindComponentByClass<UTerWorldProgressComponent>()
				|| Actor->FindComponentByClass<UTerEventHostComponent>()))
			{
				return Actor;
			}
		}
		return nullptr;
	}
}

bool UTerWorldStreamingSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTerWorldStreamingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UTerWorldResetSubsystem>();
	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetWorld()->GetGameInstance()))
	{
		ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	}
}

void UTerWorldStreamingSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	for (ULevelStreaming* Level : InWorld.GetStreamingLevels())
	{
		if (Level)
		{
			const FName Key(*UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()));
			InitialLevels.Add(Key, TPair<bool, bool>(Level->ShouldBeLoaded(), Level->GetShouldBeVisibleFlag()));
		}
	}
}

void UTerWorldStreamingSubsystem::Deinitialize()
{
	bEnding = true;
	ResetListener.Unregister();
	GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	for (TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		if (Pair.Value.AssetLoad)
		{
			Pair.Value.AssetLoad->CancelHandle();
		}
		DestroySource(Pair.Value.Source);
	}
	DestroySource(ActiveAreaSource);
	for (AActor* Source : RestorationSources)
	{
		DestroySource(Source);
	}
	RestorationSources.Reset();
	ActiveAreaSource = nullptr;
	Requests.Reset();
	States.Reset();
	OnRequestFinished.Clear();
	OnRestorationFinished.Clear();
	Super::Deinitialize();
}

bool UTerWorldStreamingSubsystem::TryAcquireTransition(UObject* Owner, FGuid RequestId)
{
	if (!IsValid(Owner) || !RequestId.IsValid() || bRestoring || bRestorationFailed || IsTransitionHeld())
	{
		return false;
	}
	TransitionOwner = Owner;
	TransitionId = RequestId;
	return true;
}

void UTerWorldStreamingSubsystem::ReleaseTransition(UObject* Owner, FGuid RequestId)
{
	if (TransitionOwner == Owner && TransitionId == RequestId)
	{
		TransitionOwner.Reset();
		TransitionId.Invalidate();
	}
}

bool UTerWorldStreamingSubsystem::IsTransitionHeld() const
{
	return TransitionOwner.IsValid();
}

bool UTerWorldStreamingSubsystem::IsRestoring() const
{
	return bRestoring;
}

FGuid UTerWorldStreamingSubsystem::GetRestorationId() const
{
	return RestorationId;
}

bool UTerWorldStreamingSubsystem::HasRestorationFailed() const
{
	return bRestorationFailed;
}

FGuid UTerWorldStreamingSubsystem::RequestPreload(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition)
{
	return StartRequest(Owner, FlowId, Definition, false);
}

FGuid UTerWorldStreamingSubsystem::RequestActivation(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition)
{
	return StartRequest(Owner, FlowId, Definition, true);
}

FGuid UTerWorldStreamingSubsystem::StartRequest(UObject* Owner, FGuid FlowId, UTerWorldStreamingDefinition* Definition, bool bActivation)
{
	const FGuid Id = FGuid::NewGuid();
	FTerWorldStreamingRequest& Request = Requests.Add(Id);
	Request.Owner = Owner;
	Request.FlowId = FlowId;
	Request.Definition = Definition;
	Request.bActivation = bActivation;
	if (!IsValid(Owner) || Owner->GetWorld() != GetWorld() || !FlowId.IsValid() || !IsValid(Definition)
		|| GetWorld()->GetNetMode() == NM_Client || bEnding || bRestoring || bRestorationFailed
		|| (bActivation && TransitionOwner != Owner)
		|| !FMath::IsFinite(Definition->LoadTimeout) || Definition->LoadTimeout <= 0.0f
		|| !FMath::IsFinite(Definition->ActivationTimeout) || Definition->ActivationTimeout <= 0.0f
		|| ((Definition->Mode == ETerWorldStreamingMode::WorldPartition) != GetWorld()->IsPartitionedWorld()))
	{
		FailRequest(Id, FText::FromString(TEXT("Invalid streaming owner, definition, world mode, deadline or transition ownership.")));
		return Id;
	}
	Request.Deadline = FPlatformTime::Seconds() + Definition->LoadTimeout;
	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<UDataLayerAsset>& Layer : Definition->ShowDataLayers)
	{
		Paths.AddUnique(Layer.ToSoftObjectPath());
	}
	for (const TSoftObjectPtr<UDataLayerAsset>& Layer : Definition->HideDataLayers)
	{
		Paths.AddUnique(Layer.ToSoftObjectPath());
	}
	if (!Paths.IsEmpty())
	{
		Request.AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
		if (!Request.AssetLoad)
		{
			FailRequest(Id, FText::FromString(TEXT("Could not request Data Layer asset loading.")));
		}
	}
	Wake();
	return Id;
}

bool UTerWorldStreamingSubsystem::RegisterLevel(const TSoftObjectPtr<UWorld>& Target, bool bHiding, FName& Key, FText& Error)
{
	const FString Package = Target.ToSoftObjectPath().GetLongPackageName();
	Key = FName(*Package);
	ULevelStreaming* Found = nullptr;
	for (ULevelStreaming* Level : GetWorld()->GetStreamingLevels())
	{
		if (Level && UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()) == Package)
		{
			Found = Level;
			break;
		}
	}
	const ATerGameMode* GameMode = GetWorld()->GetAuthGameMode<ATerGameMode>();
	const bool bStartup = GameMode && GameMode->IsRequiredStartupLevel(Key);
	if (!Found || !InitialLevels.Contains(Key) || !Found->EditorStreamingVolumes.IsEmpty()
		|| (bHiding && (bStartup || Found->IsA<ULevelStreamingAlwaysLoaded>())))
	{
		Error = FText::FromString(FString::Printf(TEXT("Level '%s' is missing, volume-controlled, or mandatory startup terrain cannot be hidden."), *Package));
		return false;
	}
	if (!States.Contains(Key))
	{
		FTerWorldStreamingState State;
		State.Level = Found;
		State.bDefaultLoaded = bStartup || InitialLevels[Key].Key;
		State.bDefaultVisible = bStartup || InitialLevels[Key].Value;
		State.bLoaded = Found->ShouldBeLoaded();
		State.bVisible = Found->GetShouldBeVisibleFlag();
		States.Add(Key, State);
	}
	return true;
}

bool UTerWorldStreamingSubsystem::ValidateLevelParticipants(FTerWorldStreamingRequest& Request, FName Key, FText& Error)
{
	if (Request.CheckedParticipantLevels.Contains(Key))
	{
		return true;
	}
	ULevelStreaming* Level = States.FindChecked(Key).Level.Get();
	ULevel* LoadedLevel = Level ? Level->GetLoadedLevel() : nullptr;
	if (!LoadedLevel)
	{
		return true;
	}
	Request.CheckedParticipantLevels.Add(Key);
	if (AActor* Actor = TerWorldStreamingSubsystemPrivate::FindRegisteredParticipant(LoadedLevel))
	{
		Error = FText::FromString(FString::Printf(
			TEXT("Streaming level '%s' contains '%s'; keep spawn/progress/event participants outside reset-removed terrain."),
			*Key.ToString(), *Actor->GetPathName()));
		return false;
	}
	return true;
}

bool UTerWorldStreamingSubsystem::RegisterDataLayer(UDataLayerAsset* Target, FName& Key, FText& Error)
{
	UDataLayerManager* Manager = GetWorld()->GetDataLayerManager();
	const UDataLayerInstance* Instance = Manager && Target ? Manager->GetDataLayerInstanceFromAsset(Target) : nullptr;
	if (!Instance || !Instance->IsRuntime())
	{
		Error = FText::FromString(TEXT("Data Layer is missing from this world or is not a Runtime Data Layer."));
		return false;
	}
	Key = FName(*Target->GetPathName());
	if (!States.Contains(Key))
	{
		FTerWorldStreamingState State;
		State.DataLayer = Target;
		State.bDefaultLoaded = Instance->GetInitialRuntimeState() != EDataLayerRuntimeState::Unloaded;
		State.bDefaultVisible = Instance->GetInitialRuntimeState() == EDataLayerRuntimeState::Activated;
		State.bLoaded = Instance->GetRuntimeState() != EDataLayerRuntimeState::Unloaded;
		State.bVisible = Instance->GetRuntimeState() == EDataLayerRuntimeState::Activated;
		States.Add(Key, State);
	}
	return true;
}

bool UTerWorldStreamingSubsystem::ResolveTargets(FTerWorldStreamingRequest& Request, FText& Error)
{
	UTerWorldStreamingDefinition* Definition = Request.Definition;
	for (int32 TargetGroup = 0; TargetGroup < 2; ++TargetGroup)
	{
		const bool bHide = TargetGroup == 1;
		TArray<FName>& Keys = bHide ? Request.Hide : Request.Show;
		if (Definition->Mode == ETerWorldStreamingMode::Sublevel)
		{
			for (const TSoftObjectPtr<UWorld>& Target : bHide ? Definition->HideLevels : Definition->ShowLevels)
			{
				FName Key;
				if (!RegisterLevel(Target, bHide, Key, Error))
				{
					return false;
				}
				Keys.AddUnique(Key);
			}
		}
		else
		{
			for (const TSoftObjectPtr<UDataLayerAsset>& Target : bHide ? Definition->HideDataLayers : Definition->ShowDataLayers)
			{
				FName Key;
				if (!RegisterDataLayer(Target.Get(), Key, Error))
				{
					return false;
				}
				Keys.AddUnique(Key);
			}
		}
	}
	for (FName Key : Request.Hide)
	{
		if (Request.Show.Contains(Key))
		{
			Error = FText::FromString(TEXT("A streaming target cannot be both shown and hidden."));
			return false;
		}
		if (!ValidateLevelParticipants(Request, Key, Error))
		{
			return false;
		}
	}
	if (Definition->Mode == ETerWorldStreamingMode::WorldPartition)
	{
		if (Definition->StreamingLocation.ContainsNaN() || Definition->RestorationLocation.ContainsNaN()
			|| !FMath::IsFinite(Definition->StreamingRadius) || Definition->StreamingRadius <= 0.0f)
		{
			Error = FText::FromString(TEXT("Invalid World Partition destination coverage."));
			return false;
		}
		Request.Source = CreateSource(Definition->StreamingLocation, Definition->StreamingRadius, Request.bActivation);
		if (!Request.Source)
		{
			Error = FText::FromString(TEXT("Could not create destination streaming source."));
			return false;
		}
		const FSoftObjectPath DefinitionPath(Definition);
		if (Request.bActivation && !RestorationDefinitions.Contains(DefinitionPath))
		{
			AActor* BaselineSource = CreateSource(Definition->RestorationLocation, Definition->StreamingRadius, true);
			if (!BaselineSource)
			{
				Error = FText::FromString(TEXT("Could not create baseline restoration coverage."));
				return false;
			}
			BaselineSource->FindComponentByClass<UWorldPartitionStreamingSourceComponent>()->DisableStreamingSource();
			RestorationSources.Add(BaselineSource);
			RestorationDefinitions.Add(DefinitionPath);
		}
	}
	Request.bResolved = true;
	Request.EarliestFrame = GFrameCounter + 2;
	if (Request.bActivation)
	{
		Request.Deadline = FPlatformTime::Seconds() + Definition->ActivationTimeout;
	}
	return true;
}

void UTerWorldStreamingSubsystem::GetDesiredState(FName Key, bool& bLoaded, bool& bVisible) const
{
	const FTerWorldStreamingState& State = States.FindChecked(Key);
	bLoaded = State.bLoaded;
	bVisible = State.bVisible;
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		if (!Request.bResolved || !Request.Owner.IsValid()
			|| (Request.Status != ETerWorldStreamingStatus::Pending && Request.Status != ETerWorldStreamingStatus::Ready))
		{
			continue;
		}
		if (Request.Show.Contains(Key))
		{
			bLoaded = true;
			bVisible |= Request.bActivation;
		}
	}
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		const FTerWorldStreamingRequest& Request = Pair.Value;
		if (Request.bCommit && Request.bResolved && Request.Owner.IsValid()
			&& Request.Status == ETerWorldStreamingStatus::Pending && Request.Hide.Contains(Key))
		{
			bLoaded = !Request.Definition->bUnloadHiddenTargets;
			bVisible = false;
		}
	}
}

void UTerWorldStreamingSubsystem::ApplyTargets()
{
	for (TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		bool bLoaded;
		bool bVisible;
		GetDesiredState(Pair.Key, bLoaded, bVisible);
		if (ULevelStreaming* Level = Pair.Value.Level.Get())
		{
			Level->bShouldBlockOnLoad = false;
			Level->bShouldBlockOnUnload = false;
			Level->SetShouldBeVisible(bVisible);
			Level->SetShouldBeLoaded(bLoaded);
		}
		else if (UDataLayerManager* Manager = GetWorld()->GetDataLayerManager())
		{
			EDataLayerRuntimeState Desired = EDataLayerRuntimeState::Unloaded;
			if (bVisible)
			{
				Desired = EDataLayerRuntimeState::Activated;
			}
			else if (bLoaded)
			{
				Desired = EDataLayerRuntimeState::Loaded;
			}
			const UDataLayerInstance* Layer = Manager->GetDataLayerInstanceFromAsset(Pair.Value.DataLayer);
			if (Layer && Layer->GetRuntimeState() != Desired)
			{
				Manager->SetDataLayerInstanceRuntimeState(Layer, Desired);
			}
		}
	}
}

bool UTerWorldStreamingSubsystem::IsTargetReady(FName Key, bool bLoaded, bool bVisible, FText& Error) const
{
	const FTerWorldStreamingState& State = States.FindChecked(Key);
	if (ULevelStreaming* Level = State.Level.Get())
	{
		if (bLoaded && Level->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad)
		{
			Error = FText::FromString(FString::Printf(TEXT("Level failed to load: %s"), *Key.ToString()));
			return false;
		}
		return Level->IsLevelLoaded() == bLoaded && Level->IsLevelVisible() == bVisible && !Level->IsStreamingStatePending();
	}
	UDataLayerManager* Manager = GetWorld()->GetDataLayerManager();
	const UDataLayerInstance* Layer = Manager ? Manager->GetDataLayerInstanceFromAsset(State.DataLayer) : nullptr;
	EDataLayerRuntimeState Desired = EDataLayerRuntimeState::Unloaded;
	if (bVisible)
	{
		Desired = EDataLayerRuntimeState::Activated;
	}
	else if (bLoaded)
	{
		Desired = EDataLayerRuntimeState::Loaded;
	}
	if (!Layer)
	{
		Error = FText::FromString(TEXT("Streaming target left the world."));
		return false;
	}
	return Layer->GetRuntimeState() == Desired && Layer->GetEffectiveRuntimeState() == Desired;
}

bool UTerWorldStreamingSubsystem::IsSettled() const
{
	if (bRestoring && GFrameCounter < RestorationEarliestFrame)
	{
		return false;
	}
	TArray<AActor*, TInlineAllocator<4>> Sources;
	Sources.Add(ActiveAreaSource);
	for (AActor* Source : RestorationSources)
	{
		Sources.Add(Source);
	}
	for (AActor* Actor : Sources)
	{
		if (IsValid(Actor))
		{
			const UWorldPartitionStreamingSourceComponent* Source = Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>();
			if (Source && Source->IsStreamingSourceEnabled() && !Source->IsStreamingCompleted())
			{
				return false;
			}
		}
	}
	for (const TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		bool bLoaded;
		bool bVisible;
		GetDesiredState(Pair.Key, bLoaded, bVisible);
		FText Error;
		if (!IsTargetReady(Pair.Key, bLoaded, bVisible, Error))
		{
			return false;
		}
	}
	return true;
}

bool UTerWorldStreamingSubsystem::CommitTransition(FGuid RequestId)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request || !Request->bActivation || Request->Status != ETerWorldStreamingStatus::Ready || bRestoring)
	{
		return false;
	}
	Request->bCommit = true;
	Request->EarliestFrame = GFrameCounter + 2;
	Request->Status = ETerWorldStreamingStatus::Pending;
	Request->bNotify = false;
	Request->Deadline = FPlatformTime::Seconds() + Request->Definition->ActivationTimeout;
	Wake();
	return true;
}

void UTerWorldStreamingSubsystem::FailRequest(FGuid RequestId, const FText& Error)
{
	FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request)
	{
		return;
	}
	Request->Status = ETerWorldStreamingStatus::Failed;
	Request->Error = Error;
	if (Request->AssetLoad)
	{
		Request->AssetLoad->CancelHandle();
	}
	Request->bNotify = true;
	DestroySource(Request->Source);
	Request->Source = nullptr;
	UE_LOG(LogTer, Warning, TEXT("World streaming %s: %s"), *RequestId.ToString(), *Error.ToString());
	Wake();
}

ETerWorldStreamingStatus UTerWorldStreamingSubsystem::GetRequestStatus(FGuid RequestId, FText& Error) const
{
	const FTerWorldStreamingRequest* Request = Requests.Find(RequestId);
	if (!Request)
	{
		return ETerWorldStreamingStatus::Cancelled;
	}
	Error = Request->Error;
	return Request->Status;
}

AActor* UTerWorldStreamingSubsystem::CreateSource(const FVector& Location, float Radius, bool bActivated)
{
	FActorSpawnParameters Parameters;
	Parameters.OverrideLevel = GetWorld()->PersistentLevel;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(Location, FRotator::ZeroRotator, Parameters);
	if (!Actor)
	{
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Location);
	UWorldPartitionStreamingSourceComponent* Source = NewObject<UWorldPartitionStreamingSourceComponent>(Actor);
	Source->TargetState = bActivated ? EStreamingSourceTargetState::Activated : EStreamingSourceTargetState::Loaded;
	FStreamingSourceShape Shape;
	Shape.bUseGridLoadingRange = false;
	Shape.Radius = Radius;
	Source->Shapes.Add(Shape);
	Actor->AddInstanceComponent(Source);
	Source->RegisterComponent();
	Source->EnableStreamingSource();
	return Actor;
}

void UTerWorldStreamingSubsystem::DestroySource(AActor* Source)
{
	if (IsValid(Source) && !Source->IsActorBeingDestroyed())
	{
		Source->Destroy();
	}
}

void UTerWorldStreamingSubsystem::CancelRequest(FGuid RequestId)
{
	if (bEnding)
	{
		return;
	}
	FTerWorldStreamingRequest Request;
	if (Requests.RemoveAndCopyValue(RequestId, Request))
	{
		if (Request.AssetLoad)
		{
			Request.AssetLoad->CancelHandle();
		}
		DestroySource(Request.Source);
		Wake();
	}
}

void UTerWorldStreamingSubsystem::ReleaseFlow(UObject* Owner, FGuid FlowId)
{
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (Requests.FindChecked(Id).Owner == Owner && Requests.FindChecked(Id).FlowId == FlowId
			&& !Requests.FindChecked(Id).bActivation)
		{
			CancelRequest(Id);
		}
	}
}

void UTerWorldStreamingSubsystem::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || bEnding || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	bRestoring = true;
	RestorationId = FGuid::NewGuid();
	RestorationEarliestFrame = GFrameCounter + 2;
	bRestorationFailed = false;
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		CancelRequest(Id);
	}
	TransitionOwner.Reset();
	TransitionId.Invalidate();
	DestroySource(ActiveAreaSource);
	ActiveAreaSource = nullptr;
	for (AActor* Actor : RestorationSources)
	{
		if (IsValid(Actor))
		{
			Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>()->EnableStreamingSource();
		}
	}
	for (TPair<FName, FTerWorldStreamingState>& Pair : States)
	{
		// R5 only authors temporary changes. Permanent Save/Progress-derived targets remain a later integration.
		Pair.Value.bLoaded = Pair.Value.bDefaultLoaded;
		Pair.Value.bVisible = Pair.Value.bDefaultVisible;
	}
	RestorationDeadline = FPlatformTime::Seconds() + 60.0;
	Wake();
}

void UTerWorldStreamingSubsystem::Wake()
{
	if (bEnding)
	{
		return;
	}
	// Every request lifecycle change grants cleanup its own bounded window, independent of request deadlines.
	SettlementDeadline = FPlatformTime::Seconds() + TerWorldStreamingSubsystemPrivate::SettlementTimeoutSeconds;
	if (!GetWorld()->GetTimerManager().IsTimerActive(PollTimer))
	{
		GetWorld()->GetTimerManager().SetTimer(PollTimer, this, &ThisClass::Poll, 0.05f, true);
	}
}

void UTerWorldStreamingSubsystem::Poll()
{
	if (bEnding || GetWorld()->bIsTearingDown)
	{
		return;
	}
	TArray<FGuid> Ids;
	Requests.GetKeys(Ids);
	const double Now = FPlatformTime::Seconds();
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest& Request = Requests.FindChecked(Id);
		if (!Request.Owner.IsValid())
		{
			CancelRequest(Id);
			continue;
		}
		if (Request.Status != ETerWorldStreamingStatus::Pending)
		{
			continue;
		}
		if (Now >= Request.Deadline)
		{
			FailRequest(Id, FText::FromString(TEXT("World streaming request timed out.")));
			continue;
		}
		if (!Request.bResolved && (!Request.AssetLoad || Request.AssetLoad->HasLoadCompleted()))
		{
			FText Error;
			if (!ResolveTargets(Request, Error))
			{
				FailRequest(Id, Error);
			}
		}
	}
	ApplyTargets();
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest& Request = Requests.FindChecked(Id);
		if (Request.Status != ETerWorldStreamingStatus::Pending || !Request.bResolved || GFrameCounter < Request.EarliestFrame)
		{
			continue;
		}
		bool bReady = true;
		FText Error;
		for (FName Key : Request.Show)
		{
			const bool bVisible = Request.bActivation || States.FindChecked(Key).bVisible;
			bReady &= IsTargetReady(Key, true, bVisible, Error);
			const FTerWorldStreamingState& State = States.FindChecked(Key);
			ULevelStreaming* Level = State.Level.Get();
			if (!State.bDefaultVisible && Level && Level->IsLevelLoaded())
			{
				bReady &= ValidateLevelParticipants(Request, Key, Error);
			}
		}
		if (Request.bCommit)
		{
			for (FName Key : Request.Hide)
			{
				bReady &= IsTargetReady(Key, !Request.Definition->bUnloadHiddenTargets, false, Error);
			}
		}
		if (Request.Source)
		{
			const UWorldPartitionStreamingSourceComponent* Source = Request.Source->FindComponentByClass<UWorldPartitionStreamingSourceComponent>();
			bReady &= Source && Source->IsStreamingCompleted();
		}
		if (!Error.IsEmpty())
		{
			FailRequest(Id, Error);
		}
		else if (bReady)
		{
			Request.Status = Request.bCommit ? ETerWorldStreamingStatus::Completed : ETerWorldStreamingStatus::Ready;
			Request.bNotify = true;
			Wake();
			if (Request.bCommit)
			{
				for (FName Key : Request.Show)
				{
					States[Key].bLoaded = true;
					States[Key].bVisible = true;
				}
				for (FName Key : Request.Hide)
				{
					States[Key].bLoaded = !Request.Definition->bUnloadHiddenTargets;
					States[Key].bVisible = false;
				}
				DestroySource(ActiveAreaSource);
				ActiveAreaSource = Request.Source;
				Request.Source = nullptr;
				for (AActor* Actor : RestorationSources)
				{
					// Baseline sources stay enabled after restoration to keep cells around the respawn coordinates resident.
					// Only the next committed destination takes over that coverage.
					if (IsValid(Actor))
					{
						if (UWorldPartitionStreamingSourceComponent* Source = Actor->FindComponentByClass<UWorldPartitionStreamingSourceComponent>())
						{
							Source->DisableStreamingSource();
						}
					}
				}
			}
		}
	}
	if (bRestoring && (IsSettled() || Now >= RestorationDeadline))
	{
		bRestorationFailed = !IsSettled();
		bRestoring = false;
		const FText Error = bRestorationFailed ? FText::FromString(TEXT("World space restoration failed or timed out.")) : FText();
		const FGuid CompletedRestore = RestorationId;
		OnRestorationFinished.Broadcast(CompletedRestore, !bRestorationFailed, Error);
	}
	// State is committed before callbacks; callbacks may release flows or create requests.
	Requests.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		FTerWorldStreamingRequest* Request = Requests.Find(Id);
		if (Request && Request->bNotify && Request->Status != ETerWorldStreamingStatus::Pending)
		{
			Request->bNotify = false;
			const ETerWorldStreamingStatus Status = Request->Status;
			OnRequestFinished.Broadcast(Id, Status);
		}
	}
	bool bPending = bRestoring;
	for (const TPair<FGuid, FTerWorldStreamingRequest>& Pair : Requests)
	{
		bPending |= Pair.Value.Status == ETerWorldStreamingStatus::Pending || Pair.Value.bNotify;
	}
	if (!bPending)
	{
		if (IsSettled())
		{
			GetWorld()->GetTimerManager().ClearTimer(PollTimer);
		}
		else if (Now >= SettlementDeadline)
		{
			UE_LOG(LogTer, Warning, TEXT("Streaming cleanup did not settle within its bounded window; pausing polling until the next request or reset."));
			GetWorld()->GetTimerManager().ClearTimer(PollTimer);
		}
	}
}
