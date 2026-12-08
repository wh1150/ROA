#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveTags.h"

void UTerGlobalWorldProgressSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UTerSaveGameSubsystem* Save = Collection.InitializeDependency<UTerSaveGameSubsystem>();
	UGameplayMessageSubsystem* Messages = Collection.InitializeDependency<UGameplayMessageSubsystem>();
	SaveSubsystem = Save;
	LoadStartedHandle = Save->OnRuntimeLoadStarted.AddUObject(this, &ThisClass::HandleRuntimeLoadStarted);
	SectionsAppliedHandle = Save->OnSaveSectionsApplied.AddUObject(this, &ThisClass::HandleSaveSectionsApplied);
	LoadCompletedHandle = Messages->RegisterListener<FTerSaveOperationCompletedMessage>(
		TerSaveTags::Message_LoadCompleted, this, &ThisClass::HandleLoadCompleted);
}

void UTerGlobalWorldProgressSubsystem::Deinitialize()
{
	if (UTerSaveGameSubsystem* Save = SaveSubsystem.Get())
	{
		Save->OnRuntimeLoadStarted.Remove(LoadStartedHandle);
		Save->OnSaveSectionsApplied.Remove(SectionsAppliedHandle);
		Save->UnregisterSaveSectionParticipant(this);
	}
	LoadCompletedHandle.Unregister();
	OnSnapshotReady.Clear();
	OnProgressChanged.Clear();
	Super::Deinitialize();
}

bool UTerGlobalWorldProgressSubsystem::RegisterSaveSection()
{
	UTerSaveGameSubsystem* Save = SaveSubsystem.Get();
	return Save && (Save->IsSaveSectionParticipantRegistered(this) || Save->RegisterSaveSectionParticipant(this));
}

void UTerGlobalWorldProgressSubsystem::EnsureSessionStarted()
{
	const UTerSaveGameSubsystem* Save = SaveSubsystem.Get();
	// A destination gameplay world is not a new game when this GameInstance already has a session.
	if (!bSessionActive && Save && !Save->HasPendingLoadForNextRuntime() && !Save->IsRuntimeLoadPending())
	{
		ResetSession(true);
	}
}

bool UTerGlobalWorldProgressSubsystem::StartNewGame()
{
	UTerSaveGameSubsystem* Save = SaveSubsystem.Get();
	if (!Save || Save->IsSaveInProgress() || Save->IsRuntimeLoadPending()) return false;
	Save->ClearPendingLoadForNextRuntime();
	Save->ClearLastPendingLoadFailure();
	ResetSession(true);
	return true;
}

void UTerGlobalWorldProgressSubsystem::EndGameplaySession()
{
	if (UTerSaveGameSubsystem* Save = SaveSubsystem.Get()) Save->ClearPendingLoadForNextRuntime();
	// Preserve the save subsystem's last failure so the destination menu can still display it.
	ResetSession(false);
}

void UTerGlobalWorldProgressSubsystem::ResetSession(const bool bStartSession)
{
	CompletedByMap.Reset();
	DropCountsByMap.Reset();
	++DropSnapshotGeneration;
	LastRest = {};
	CurrentMap.Reset();
	PreparedData.Reset();
	bSessionActive = bStartSession;
	bSnapshotReady = bStartSession;
	if (bStartSession) OnSnapshotReady.Broadcast(true);
}

int32 UTerGlobalWorldProgressSubsystem::GetDropCount(const FString& MapPackage, const FString& DropKey) const
{
	const TMap<FString, int32>* Counts = DropCountsByMap.Find(MapPackage);
	return Counts ? Counts->FindRef(DropKey) : 0;
}

void UTerGlobalWorldProgressSubsystem::RecordDrop(const FString& MapPackage, const FString& DropKey)
{
	int32& Count = DropCountsByMap.FindOrAdd(MapPackage).FindOrAdd(DropKey);
	if (Count < MAX_int32)
	{
		++Count;
	}
}

bool UTerGlobalWorldProgressSubsystem::IsCompleted(const FString& MapPackage, const FTerWorldProgressKey& Key) const
{
	const TSet<FTerWorldProgressKey>* Completed = CompletedByMap.Find(MapPackage);
	return IsProgressReady() && Key.IsValid() && Completed && Completed->Contains(Key);
}

bool UTerGlobalWorldProgressSubsystem::RecordCompleted(const FString& MapPackage, const FTerWorldProgressKey& Key)
{
	if (!IsProgressReady() || MapPackage.IsEmpty() || !Key.IsValid()) return false;
	TSet<FTerWorldProgressKey>& Completed = CompletedByMap.FindOrAdd(MapPackage);
	if (Completed.Contains(Key)) return false;
	Completed.Add(Key);
	OnProgressChanged.Broadcast(ETerWorldProgressChange::Completed, MapPackage, Key);
	return true;
}

bool UTerGlobalWorldProgressSubsystem::SetLastRest(const FString& MapPackage, const FGuid Id)
{
	if (!IsProgressReady() || MapPackage.IsEmpty()) return false;
	const FString RestMap = Id.IsValid() ? MapPackage : FString();
	if (LastRest.MapPackage == RestMap && LastRest.Id == Id) return false;
	LastRest.MapPackage = RestMap;
	LastRest.Id = Id;
	OnProgressChanged.Broadcast(ETerWorldProgressChange::LastRest, MapPackage, {});
	return true;
}

bool UTerGlobalWorldProgressSubsystem::SetCurrentMap(const FString& MapPackage)
{
	if (!IsProgressReady() || MapPackage.IsEmpty()) return false;
	CurrentMap = MapPackage;
	return true;
}

void UTerGlobalWorldProgressSubsystem::HandleRuntimeLoadStarted()
{
	bSnapshotReady = false;
}

void UTerGlobalWorldProgressSubsystem::HandleSaveSectionsApplied()
{
	bSessionActive = true;
	bSnapshotReady = true;
	OnSnapshotReady.Broadcast(true);
}

void UTerGlobalWorldProgressSubsystem::HandleLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	if (Message.Result != ETerSaveOperationResult::Failed || !bSessionActive || bSnapshotReady) return;
	bSnapshotReady = true;
	OnSnapshotReady.Broadcast(false);
}
