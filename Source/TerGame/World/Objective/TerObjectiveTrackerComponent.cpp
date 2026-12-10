#include "World/Objective/TerObjectiveTrackerComponent.h"

#include "AbilitySystemComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "World/Objective/TerObjectiveSettings.h"
#include "World/Objective/TerObjectiveTargetComponent.h"

UTerObjectiveTrackerComponent::UTerObjectiveTrackerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerObjectiveTrackerComponent::BeginPlay()
{
	Super::BeginPlay();
	ATerPlayerState* Player = Cast<ATerPlayerState>(GetOwner());
	if (!Player || !Player->HasAuthority())
	{
		return;
	}
	if (UGameInstance* GameInstance = GetWorld()->GetGameInstance())
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->RegisterSaveSectionParticipant(this);
	}

	PlayerASC = Player->GetAbilitySystemComponent();
	if (UAbilitySystemComponent* ASC = PlayerASC.Get())
	{
		PlayerEventHandle = ASC->AddGameplayEventTagContainerDelegate(
			FGameplayTagContainer(TerPlayerEventTags::Event),
			FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandlePlayerEvent));
	}

	const TSoftObjectPtr<UDataTable> Table = GetDefault<UTerObjectiveSettings>()->ObjectiveTable;
	if (Table.IsNull())
	{
		SetObjectiveTable(nullptr);
		return;
	}
	TableLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Table.ToSoftObjectPath(), FStreamableDelegate::CreateWeakLambda(this, [this, Table]()
		{
			SetObjectiveTable(Table.Get());
		}));
}

void UTerObjectiveTrackerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAbilitySystemComponent* ASC = PlayerASC.Get())
	{
		ASC->RemoveGameplayEventTagContainerDelegate(FGameplayTagContainer(TerPlayerEventTags::Event), PlayerEventHandle);
	}
	PlayerASC.Reset();
	PlayerEventHandle.Reset();
	if (TableLoadHandle)
	{
		TableLoadHandle->CancelHandle();
		TableLoadHandle.Reset();
	}
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->UnregisterSaveSectionParticipant(this);
	}
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

bool UTerObjectiveTrackerComponent::Issue(FName Id, bool bResetProgress)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	if (ObjectiveTable && !FindRow(Id))
	{
		UE_LOG(LogTer, Warning, TEXT("Objective Issue: unknown ID '%s'."), *Id.ToString());
		return false;
	}
	if (Completed.Contains(Id))
	{
		return true;
	}
	FTerObjectiveProgress* Progress = Active.FindByPredicate([Id](const FTerObjectiveProgress& Entry)
	{
		return Entry.ObjectiveId == Id;
	});
	if (Progress)
	{
		if (bResetProgress && Progress->Count != 0)
		{
			Progress->Count = 0;
			OnObjectivesChanged.Broadcast();
		}
		return true;
	}
	FTerObjectiveProgress Entry;
	Entry.ObjectiveId = Id;
	Active.Add(Entry);
	OnObjectivesChanged.Broadcast();
	return true;
}

void UTerObjectiveTrackerComponent::SetObjectiveTable(UDataTable* Table)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || ObjectiveTable)
	{
		return;
	}
	if (!Table || Table->GetRowStruct() != FTerObjectiveRow::StaticStruct())
	{
		UE_LOG(LogTer, Warning, TEXT("Objectives: no valid objective table; progress is retained and events are ignored."));
		return;
	}
	ObjectiveTable = Table;
	ReconcileTable();
}

bool UTerObjectiveTrackerComponent::Complete(FName Id)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	if (Completed.Contains(Id))
	{
		return true;
	}
	Completed.Add(Id);
	Active.RemoveAll([Id](const FTerObjectiveProgress& Entry)
	{
		return Entry.ObjectiveId == Id;
	});
	TArray<FName> NewlyCompleted;
	NewlyCompleted.Add(Id);
	NotifyChanges(NewlyCompleted);
	return true;
}

bool UTerObjectiveTrackerComponent::Reset(FName Id)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	if (ObjectiveTable && !FindRow(Id))
	{
		UE_LOG(LogTer, Warning, TEXT("Objective Reset: unknown ID '%s'."), *Id.ToString());
		return false;
	}

	const int32 RemovedCompleted = Completed.Remove(Id);
	const int32 RemovedActive = Active.RemoveAll([Id](const FTerObjectiveProgress& Entry)
	{
		return Entry.ObjectiveId == Id;
	});

	if (RemovedCompleted > 0 || RemovedActive > 0)
	{
		OnObjectivesChanged.Broadcast();
	}

	return true;
}

bool UTerObjectiveTrackerComponent::IsCompleted(FName Id) const
{
	return Completed.Contains(Id);
}

const TArray<FTerObjectiveProgress>& UTerObjectiveTrackerComponent::GetActiveObjectives() const
{
	return Active;
}

const TSet<FName>& UTerObjectiveTrackerComponent::GetCompletedObjectives() const
{
	return Completed;
}

const FTerObjectiveRow* UTerObjectiveTrackerComponent::FindRow(FName Id) const
{
	return ObjectiveTable ? ObjectiveTable->FindRow<FTerObjectiveRow>(Id, TEXT("Objectives"), false) : nullptr;
}

void UTerObjectiveTrackerComponent::HandlePlayerEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (Active.IsEmpty() || !ObjectiveTable || !Payload || !GetOwner()->HasAuthority())
	{
		return;
	}
	TSet<FName> TargetIds;
	bool bTargetIdsGathered = false;
	TArray<FName> NewlyCompleted;
	bool bChanged = false;
	// No callbacks during traversal. Newly issued objectives cannot consume this event.
	for (FTerObjectiveProgress& Progress : Active)
	{
		const FTerObjectiveRow* Row = FindRow(Progress.ObjectiveId);
		if (!Row || !Row->EventTag.IsValid() || !EventTag.MatchesTag(Row->EventTag))
		{
			continue;
		}
		if (!Row->TargetId.IsNone())
		{
			if (!bTargetIdsGathered)
			{
				UTerObjectiveTargetComponent::GatherTargetIds(Payload->Target.Get(), TargetIds);
				bTargetIdsGathered = true;
			}
			if (!TargetIds.Contains(Row->TargetId))
			{
				continue;
			}
		}
		const int32 RequiredCount = FMath::Max(1, Row->RequiredCount);
		Progress.Count = FMath::Min(Progress.Count, RequiredCount - 1) + 1;
		bChanged = true;
		if (Progress.Count >= RequiredCount)
		{
			Completed.Add(Progress.ObjectiveId);
			NewlyCompleted.AddUnique(Progress.ObjectiveId);
		}
	}
	Active.RemoveAll([&NewlyCompleted](const FTerObjectiveProgress& Progress)
	{
		return NewlyCompleted.Contains(Progress.ObjectiveId);
	});
	if (bChanged)
	{
		NotifyChanges(NewlyCompleted);
	}
}

void UTerObjectiveTrackerComponent::ReconcileTable()
{
	TArray<FName> NewlyCompleted;
	for (auto It = Completed.CreateIterator(); It; ++It)
	{
		if (!FindRow(*It))
		{
			UE_LOG(LogTer, Warning, TEXT("Objective save/table reconciliation: discarding unknown completed ID '%s'."), *It->ToString());
			It.RemoveCurrent();
		}
	}
	Active.RemoveAll([this, &NewlyCompleted](FTerObjectiveProgress& Progress)
	{
		const FTerObjectiveRow* Row = FindRow(Progress.ObjectiveId);
		if (!Row)
		{
			UE_LOG(LogTer, Warning, TEXT("Objective save/table reconciliation: discarding unknown active ID '%s'."), *Progress.ObjectiveId.ToString());
			return true;
		}
		if (Completed.Contains(Progress.ObjectiveId))
		{
			return true;
		}
		if (Row->EventTag.IsValid())
		{
			const int32 RequiredCount = FMath::Max(1, Row->RequiredCount);
			Progress.Count = FMath::Clamp(Progress.Count, 0, RequiredCount);
			if (Progress.Count >= RequiredCount)
			{
				Completed.Add(Progress.ObjectiveId);
				NewlyCompleted.AddUnique(Progress.ObjectiveId);
				return true;
			}
		}
		return false;
	});
	NotifyChanges(NewlyCompleted);
}

void UTerObjectiveTrackerComponent::NotifyChanges(const TArray<FName>& NewlyCompleted)
{
	OnObjectivesChanged.Broadcast();
	for (FName Id : NewlyCompleted)
	{
		OnObjectiveCompleted.Broadcast(Id);
	}
}
