#include "World/Progress/TerWorldProgressSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerLogChannels.h"
#include "World/Progress/TerGlobalWorldProgressSubsystem.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"

bool UTerWorldProgressSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UTerWorldProgressSubsystem::RegisterSaveSection()
{
	if (GetWorld()->GetNetMode() == NM_Client || !EnsureGlobalConnection()) return false;
	UTerGlobalWorldProgressSubsystem* Progress = GlobalProgress.Get();
	if (!Progress->RegisterSaveSection()) return false;
	Progress->EnsureSessionStarted();
	return true;
}

void UTerWorldProgressSubsystem::BeginGameplayRuntime()
{
	if (bRuntimeStarted || GetWorld()->GetNetMode() == NM_Client || !EnsureGlobalConnection()) return;
	GlobalProgress->EnsureSessionStarted();
	bRuntimeStarted = true;
	if (SnapshotGeneration == 0) ++SnapshotGeneration;
	HandleGlobalSnapshotReady(false);
	if (IsProgressReady()) BroadcastChange(ETerWorldProgressChange::Loaded);
}

void UTerWorldProgressSubsystem::Deinitialize()
{
	if (UTerGlobalWorldProgressSubsystem* Progress = GlobalProgress.Get())
	{
		Progress->OnSnapshotReady.Remove(SnapshotHandle);
		Progress->OnProgressChanged.Remove(ChangeHandle);
	}
	OnSnapshotReady.Clear();
	Participants.Reset();
	GlobalProgress.Reset();
	Super::Deinitialize();
}

UTerGlobalWorldProgressSubsystem* UTerWorldProgressSubsystem::GetGlobalProgress() const
{
	if (GlobalProgress.IsValid()) return GlobalProgress.Get();
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>() : nullptr;
}

bool UTerWorldProgressSubsystem::EnsureGlobalConnection()
{
	if (GlobalProgress.IsValid()) return true;
	UTerGlobalWorldProgressSubsystem* Progress = GetGlobalProgress();
	if (!Progress) return false;
	GlobalProgress = Progress;
	SnapshotHandle = Progress->OnSnapshotReady.AddUObject(this, &ThisClass::HandleGlobalSnapshotReady);
	ChangeHandle = Progress->OnProgressChanged.AddUObject(this, &ThisClass::HandleGlobalChange);
	return true;
}

FString UTerWorldProgressSubsystem::GetCurrentMapPackage() const
{
	if (CurrentMapPackage.IsEmpty() && GetWorld()->PersistentLevel)
	{
		CurrentMapPackage = UWorld::RemovePIEPrefix(GetWorld()->PersistentLevel->GetOutermost()->GetName());
	}
	return CurrentMapPackage;
}

bool UTerWorldProgressSubsystem::IsProgressReady() const
{
	const UTerGlobalWorldProgressSubsystem* Progress = GetGlobalProgress();
	return bRuntimeStarted && Progress && Progress->IsProgressReady() && !GetCurrentMapPackage().IsEmpty();
}

bool UTerWorldProgressSubsystem::IsCompleted(const FTerWorldProgressKey& Key) const
{
	const UTerGlobalWorldProgressSubsystem* Progress = GetGlobalProgress();
	return IsProgressReady() && !bIgnoreCompletedProgress && Progress->IsCompleted(GetCurrentMapPackage(), Key);
}

bool UTerWorldProgressSubsystem::CanChangeProgress() const
{
	return IsProgressReady() && GetWorld()->GetNetMode() != NM_Client;
}

bool UTerWorldProgressSubsystem::RecordCompleted(const FTerWorldProgressKey& Key)
{
	return CanChangeProgress() && !bIgnoreCompletedProgress && GetGlobalProgress()->RecordCompleted(GetCurrentMapPackage(), Key);
}

bool UTerWorldProgressSubsystem::SetLastRestId(const FGuid Id)
{
	return CanChangeProgress() && GetGlobalProgress()->SetLastRest(GetCurrentMapPackage(), Id);
}

FGuid UTerWorldProgressSubsystem::GetLastRestId() const
{
	return GetLastRestPoint().Id;
}

FTerWorldProgressRestPoint UTerWorldProgressSubsystem::GetLastRestPoint() const
{
	const UTerGlobalWorldProgressSubsystem* Progress = GetGlobalProgress();
	return Progress ? Progress->GetLastRest() : FTerWorldProgressRestPoint();
}

void UTerWorldProgressSubsystem::SetIgnoreCompletedProgress(const bool bIgnore)
{
	if (GetWorld()->GetNetMode() == NM_Client || bIgnoreCompletedProgress == bIgnore) return;
	bIgnoreCompletedProgress = bIgnore;
	++SnapshotGeneration;
	if (IsProgressReady())
	{
		OnSnapshotReady.Broadcast();
	}
	BroadcastChange(ETerWorldProgressChange::IgnoreCompletionChanged);
}

bool UTerWorldProgressSubsystem::RegisterProgressComponent(UTerWorldProgressComponent* Component)
{
	if (!IsValid(Component) || !Component->GetPersistentId().IsValid()) return false;
	const FGuid Id = Component->GetPersistentId();
	for (auto It = Participants.CreateConstKeyIterator(Id); It; ++It)
	{
		const UTerWorldProgressComponent* Existing = It.Value().Get();
		if (!Existing) continue;
		if (Existing == Component) return true;
		if (Existing->GetOwner() != Component->GetOwner() || Existing->GetProgressKey() == Component->GetProgressKey())
		{
			UE_LOG(LogTer, Error, TEXT("World progress duplicate actor ID/key %s (%s): '%s' and '%s'. Resave/validate the level."),
				*Id.ToString(), *Component->GetProgressKey().Kind.ToString(),
				*GetPathNameSafe(Existing->GetOwner()), *GetPathNameSafe(Component->GetOwner()));
			return false;
		}
	}
	Participants.Add(Id, Component);
	return true;
}

void UTerWorldProgressSubsystem::UnregisterProgressComponent(UTerWorldProgressComponent* Component)
{
	if (!Component) return;
	Participants.RemoveSingle(Component->GetPersistentId(), TWeakObjectPtr<UTerWorldProgressComponent>(Component));
}

AActor* UTerWorldProgressSubsystem::FindProgressActor(const FGuid Id) const
{
	for (auto It = Participants.CreateConstKeyIterator(Id); It; ++It)
	{
		if (const UTerWorldProgressComponent* Component = It.Value().Get()) return Component->GetOwner();
	}
	return nullptr;
}

void UTerWorldProgressSubsystem::HandleGlobalSnapshotReady(const bool bNewSnapshot)
{
	if (bNewSnapshot) ++SnapshotGeneration;
	if (IsProgressReady())
	{
		OnSnapshotReady.Broadcast();
		if (bNewSnapshot) BroadcastChange(ETerWorldProgressChange::Loaded);
	}
}

void UTerWorldProgressSubsystem::HandleGlobalChange(const ETerWorldProgressChange Change,
	const FString& MapPackage, const FTerWorldProgressKey& Key)
{
	if (bRuntimeStarted && MapPackage == GetCurrentMapPackage()) BroadcastChange(Change, Key);
}

void UTerWorldProgressSubsystem::BroadcastChange(const ETerWorldProgressChange Change, const FTerWorldProgressKey& Key)
{
	FTerWorldProgressChangedMessage Message;
	Message.Change = Change;
	Message.Key = Key;
	const FTerWorldProgressRestPoint Rest = GetLastRestPoint();
	Message.LastRestId = Rest.Id;
	Message.LastRestMap = Rest.MapPackage;
	Message.MapPackage = GetCurrentMapPackage();
	Message.bIgnoreCompletedProgress = bIgnoreCompletedProgress;
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerWorldProgressTags::Message_Changed, Message);
	}
}
