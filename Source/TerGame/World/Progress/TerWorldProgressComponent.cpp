#include "World/Progress/TerWorldProgressComponent.h"

#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Progress/TerWorldProgressTags.h"

UTerWorldProgressComponent::UTerWorldProgressComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	CompletionKind = TerWorldProgressTags::Kind_Completed;
}

void UTerWorldProgressComponent::OnRegister()
{
	Super::OnRegister();
#if WITH_EDITOR
	SyncEditorIdentity();
#endif
}

void UTerWorldProgressComponent::PostDuplicate(const EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	bDuplicatedForPIE = DuplicateMode == EDuplicateMode::PIE;
#if WITH_EDITOR
	SyncEditorIdentity();
#endif
}

void UTerWorldProgressComponent::BeginPlay()
{
	Super::BeginPlay();
	LastResolvedGeneration = 0;
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority()) return;
	// Loaded levels and PIE duplicates preserve placed IDs; SpawnActor does neither, even with a placed template.
	const bool bPlaced = Owner->HasAnyFlags(RF_WasLoaded) || bDuplicatedForPIE || Owner->IsNetStartupActor();
	bRuntimeSpawned = !bPlaced;
	if (bPlaced)
	{
		if (!PersistentId.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("World progress actor '%s' has no saved GUID. Resave its level in the editor."), *Owner->GetPathName());
			return;
		}
		UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
		if (!Progress || !Progress->RegisterProgressComponent(this)) return;
		ProgressSubsystem = Progress;
		bRegistered = true;
		SnapshotHandle = Progress->OnSnapshotReady.AddUObject(this, &ThisClass::TryResolveProgress);
	}
	TryResolveProgress();
}

void UTerWorldProgressComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FTSTicker::GetCoreTicker().RemoveTicker(InitialResolutionTicker);
	InitialResolutionTicker.Reset();
	if (UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get())
	{
		Progress->OnSnapshotReady.Remove(SnapshotHandle);
		Progress->UnregisterProgressComponent(this);
	}
	ProgressSubsystem.Reset();
	bRegistered = false;
	bRuntimeSpawned = false;
	Super::EndPlay(EndPlayReason);
}

FTerWorldProgressKey UTerWorldProgressComponent::GetProgressKey() const
{
	FTerWorldProgressKey Key;
	Key.Kind = CompletionKind;
	Key.Id = PersistentId;
	return Key;
}

bool UTerWorldProgressComponent::IsProgressReady() const
{
	const UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get();
	return bRuntimeSpawned || (bRegistered && Progress && Progress->IsProgressReady());
}

bool UTerWorldProgressComponent::IsCompleted() const
{
	const UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get();
	return bRegistered && Progress && Progress->IsCompleted(GetProgressKey());
}

bool UTerWorldProgressComponent::RecordCompleted()
{
	UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get();
	return bRegistered && Progress && Progress->RecordCompleted(GetProgressKey());
}

bool UTerWorldProgressComponent::RecordAsLastRest()
{
	UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get();
	return bRegistered && Progress && Progress->SetLastRestId(PersistentId);
}

void UTerWorldProgressComponent::TryResolveProgress()
{
	if (!IsProgressReady() || !IsValid(GetOwner())) return;
	if (!GetOwner()->HasActorBegunPlay())
	{
		if (!InitialResolutionTicker.IsValid())
		{
			InitialResolutionTicker = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateUObject(this, &ThisClass::TickInitialResolution));
		}
		return;
	}
	const UTerWorldProgressSubsystem* Progress = ProgressSubsystem.Get();
	const uint64 Generation = bRuntimeSpawned ? 1 : Progress->GetSnapshotGeneration();
	if (LastResolvedGeneration == Generation) return;
	LastResolvedGeneration = Generation;
	OnProgressResolved.Broadcast(IsCompleted());
}

bool UTerWorldProgressComponent::TickInitialResolution(float DeltaTime)
{
	if (IsValid(GetOwner()) && !GetOwner()->HasActorBegunPlay()) return true;
	InitialResolutionTicker.Reset();
	TryResolveProgress();
	return false;
}
