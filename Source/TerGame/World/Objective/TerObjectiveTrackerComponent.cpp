#include "World/Objective/TerObjectiveTrackerComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "TerLogChannels.h"
#include "World/Objective/TerObjectiveSettings.h"
#include "World/Objective/TerObjectiveTargetComponent.h"
#include "World/Objective/TerObjectiveTargetRegistry.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

UTerObjectiveTrackerComponent::UTerObjectiveTrackerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UTerObjectiveTrackerComponent* UTerObjectiveTrackerComponent::Find(const APlayerController* Player)
{
	const APlayerState* State = Player ? Player->GetPlayerState<APlayerState>() : nullptr;
	return State ? State->FindComponentByClass<UTerObjectiveTrackerComponent>() : nullptr;
}

APlayerController* UTerObjectiveTrackerComponent::GetPlayer() const
{
	const APlayerState* State = Cast<APlayerState>(GetOwner());
	return State ? State->GetPlayerController() : nullptr;
}

void UTerObjectiveTrackerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner()->HasAuthority() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	APlayerState* State = CastChecked<APlayerState>(GetOwner());
	State->OnPawnSet.AddDynamic(this, &ThisClass::HandlePawnSet);
	if (APlayerController* Player = GetPlayer())
	{
		Player->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
	SnapshotListener = Messages.RegisterListener(TerPlayerTags::UI_Objective_Request, this, &ThisClass::HandleSnapshotRequest);
	ResetListener = Messages.RegisterListener(TerWorldResetTags::Message_Reset, this, &ThisClass::HandleReset);
	TargetsChangedHandle = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>()->OnTargetsChanged.AddUObject(
		this, &ThisClass::HandleTargetsChanged);

	if (UGameInstance* Instance = GetWorld()->GetGameInstance())
	{
		if (UTerSaveGameSubsystem* Save = Instance->GetSubsystem<UTerSaveGameSubsystem>())
		{
			Save->RegisterSaveSectionParticipant(this);
			SectionsAppliedHandle = Save->OnSaveSectionsApplied.AddUObject(this, &ThisClass::HandleSectionsApplied);
		}
	}

	const TSoftObjectPtr<UDataTable>& Table = GetDefault<UTerObjectiveSettings>()->ObjectiveTable;
	if (!Table.IsNull())
	{
		ObjectiveTable = Table.Get();
		if (!ObjectiveTable)
		{
			TableLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Table.ToSoftObjectPath(),
				FStreamableDelegate::CreateUObject(this, &ThisClass::HandleTableLoaded));
		}
	}
	HandlePawnSet(State, State->GetPawn(), nullptr);
}

void UTerObjectiveTrackerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	if (UTerObjectiveTargetRegistry* Registry = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>())
	{
		Registry->OnTargetsChanged.Remove(TargetsChangedHandle);
	}
	if (APlayerController* Player = GetPlayer())
	{
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	SnapshotListener.Unregister();
	ResetListener.Unregister();
	if (APlayerState* State = Cast<APlayerState>(GetOwner()))
	{
		State->OnPawnSet.RemoveDynamic(this, &ThisClass::HandlePawnSet);
	}
	if (TableLoad)
	{
		TableLoad->CancelHandle();
		TableLoad.Reset();
	}
	StopObservers();
	if (UAbilitySystemComponent* ASC = DeathASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeathHandle);
	}
	if (UGameInstance* Instance = GetWorld()->GetGameInstance())
	{
		if (UTerSaveGameSubsystem* Save = Instance->GetSubsystem<UTerSaveGameSubsystem>())
		{
			Save->OnSaveSectionsApplied.Remove(SectionsAppliedHandle);
			Save->UnregisterSaveSectionParticipant(this);
		}
	}

	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		RemoveEntry(Id);
	}
	OnChanged.Clear();
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

bool UTerObjectiveTrackerComponent::IsTableLoading() const
{
	return TableLoad && !TableLoad->HasLoadCompleted() && !TableLoad->WasCanceled();
}

void UTerObjectiveTrackerComponent::HandleTableLoaded()
{
	if (bEndingPlay)
	{
		return;
	}
	ObjectiveTable = GetDefault<UTerObjectiveSettings>()->ObjectiveTable.Get();
	if (!ObjectiveTable)
	{
		UE_LOG(LogTer, Warning, TEXT("Objective table async load failed."));
	}
	RebindObservers();
	OnChanged.Broadcast();
}

const FTerObjectiveRow* UTerObjectiveTrackerComponent::FindRow(FName ObjectiveId) const
{
	const UDataTable* Table = ObjectiveTable ? ObjectiveTable.Get() : GetDefault<UTerObjectiveSettings>()->ObjectiveTable.Get();
	if (!Table || Table->GetRowStruct() != FTerObjectiveRow::StaticStruct())
	{
		return nullptr;
	}
	return Table->FindRow<FTerObjectiveRow>(ObjectiveId, TEXT("Objective tracker"), false);
}

FGuid UTerObjectiveTrackerComponent::FindInstance(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId) const
{
	for (const auto& Pair : Entries)
	{
		const FTerObjectiveChangedMessage& Snapshot = Pair.Value.Snapshot;
		if (Snapshot.ObjectiveId == ObjectiveId && Snapshot.Layer == Layer
			&& (Layer == ETerObjectiveLayer::Main || Snapshot.SessionId == SessionId))
		{
			return Pair.Key;
		}
	}
	return {};
}

FTerTrackedObjective UTerObjectiveTrackerComponent::MakeEntry(
	FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, const FTerObjectiveRow& Row) const
{
	FTerTrackedObjective Entry;
	Entry.Snapshot.PlayerController = GetPlayer();
	Entry.Snapshot.RequestId = FGuid::NewGuid();
	Entry.Snapshot.SessionId = Layer == ETerObjectiveLayer::Event ? SessionId : FGuid();
	Entry.Snapshot.ObjectiveId = ObjectiveId;
	Entry.Snapshot.Layer = Layer;
	Entry.Snapshot.Title = Row.Title;
	for (const FTerObjectiveSubDefinition& Definition : Row.SubObjectives)
	{
		FTerObjectiveSubSnapshot& Sub = Entry.Snapshot.SubObjectives.AddDefaulted_GetRef();
		Sub.Key = Definition.Key;
		Sub.Text = Definition.Text;
		Sub.TargetCount = Definition.TargetCount;
		Sub.bShowMarker = Definition.bShowMarker;
	}
	return Entry;
}

bool UTerObjectiveTrackerComponent::Issue(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FString& OutError)
{
	if (bEndingPlay || !GetOwner()->HasAuthority() || !GetPlayer() || ObjectiveId.IsNone()
		|| (Layer != ETerObjectiveLayer::Main && Layer != ETerObjectiveLayer::Event)
		|| (Layer == ETerObjectiveLayer::Event && !SessionId.IsValid()))
	{
		OutError = TEXT("Objective publication requires authority, a player, ObjectiveId and a valid layer/session.");
		return false;
	}
	const FTerObjectiveRow* Row = FindRow(ObjectiveId);
	if (!Row || !Row->Validate(OutError))
	{
		if (!Row)
		{
			OutError = FString::Printf(TEXT("Objective '%s' is missing; configure/load the Objective table."), *ObjectiveId.ToString());
		}
		return false;
	}
	if ((Layer == ETerObjectiveLayer::Main && CompletedMain.Contains(ObjectiveId))
		|| FindInstance(ObjectiveId, Layer, SessionId).IsValid())
	{
		return true;
	}

	FTerTrackedObjective NewEntry = MakeEntry(ObjectiveId, Layer, SessionId, *Row);
	TArray<FTerObjectiveChangedMessage> Hidden;
	if (Layer == ETerObjectiveLayer::Main)
	{
		for (auto It = Entries.CreateIterator(); It; ++It)
		{
			if (It.Value().Snapshot.Layer == ETerObjectiveLayer::Main)
			{
				for (const auto& ObserverPair : It.Value().Observers)
				{
					if (UTerObjectiveSignalObserver* Observer = ObserverPair.Value)
					{
						Observer->Stop();
					}
				}
				FTerObjectiveChangedMessage Snapshot = It.Value().Snapshot;
				Snapshot.bVisible = false;
				Hidden.Add(Snapshot);
				It.RemoveCurrent();
			}
		}
	}
	const FGuid InstanceId = NewEntry.Snapshot.RequestId;
	Entries.Add(InstanceId, MoveTemp(NewEntry));
	RebindObservers();
	for (const FTerObjectiveChangedMessage& Snapshot : Hidden)
	{
		Publish(Snapshot);
	}
	if (const FTerTrackedObjective* Entry = Entries.Find(InstanceId))
	{
		Publish(Entry->Snapshot);
	}
	OnChanged.Broadcast();
	return true;
}

void UTerObjectiveTrackerComponent::UpdateState(FTerTrackedObjective& Entry)
{
	if (Entry.Snapshot.State != ETerObjectiveState::Completed)
	{
		const bool bAllSatisfied = !Entry.Snapshot.SubObjectives.ContainsByPredicate([](const FTerObjectiveSubSnapshot& Sub)
		{
			return !Sub.bSatisfied;
		});
		Entry.Snapshot.State = bAllSatisfied ? ETerObjectiveState::Satisfied : ETerObjectiveState::InProgress;
	}
}

bool UTerObjectiveTrackerComponent::SatisfySubObjective(
	FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FName Key, FString& OutError)
{
	bool bSatisfied = false;
	if (bEndingPlay || !GetOwner()->HasAuthority() || Key.IsNone()
		|| !QuerySatisfied(ObjectiveId, Layer, SessionId, Key, bSatisfied, OutError))
	{
		if (OutError.IsEmpty())
		{
			OutError = TEXT("Sub-objective satisfaction requires authority and a key.");
		}
		return false;
	}
	if (bSatisfied)
	{
		return true;
	}
	FTerTrackedObjective& Entry = Entries.FindChecked(FindInstance(ObjectiveId, Layer, SessionId));
	for (FTerObjectiveSubSnapshot& Sub : Entry.Snapshot.SubObjectives)
	{
		if (Sub.Key == Key)
		{
			Sub.bSatisfied = true;
			Sub.CurrentCount = FMath::Max(1, Sub.TargetCount);
			break;
		}
	}
	UpdateState(Entry);
	const FTerObjectiveChangedMessage Snapshot = Entry.Snapshot;
	StopSatisfiedObservers();
	Publish(Snapshot);
	OnChanged.Broadcast();
	return true;
}

void UTerObjectiveTrackerComponent::CountSignal(FGuid InstanceId, FName Key)
{
	FTerTrackedObjective* Entry = Entries.Find(InstanceId);
	if (bEndingPlay || !Entry || Entry->Snapshot.State == ETerObjectiveState::Completed)
	{
		return;
	}
	for (FTerObjectiveSubSnapshot& Sub : Entry->Snapshot.SubObjectives)
	{
		if (Sub.Key == Key && !Sub.bSatisfied)
		{
			Sub.CurrentCount = FMath::Min(Sub.CurrentCount + 1, FMath::Max(1, Sub.TargetCount));
			Sub.bSatisfied = Sub.CurrentCount >= FMath::Max(1, Sub.TargetCount);
			UpdateState(*Entry);
			const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
			if (Sub.bSatisfied)
			{
				StopSatisfiedObservers();
			}
			Publish(Snapshot);
			OnChanged.Broadcast();
			return;
		}
	}
}

bool UTerObjectiveTrackerComponent::QuerySatisfied(FName ObjectiveId, ETerObjectiveLayer Layer,
	FGuid SessionId, FName Key, bool& bOutSatisfied, FString& OutError) const
{
	bOutSatisfied = false;
	if (Layer == ETerObjectiveLayer::Main && CompletedMain.Contains(ObjectiveId))
	{
		const FTerObjectiveRow* Row = FindRow(ObjectiveId);
		if (!Key.IsNone() && (!Row || !Row->SubObjectives.ContainsByPredicate([Key](const FTerObjectiveSubDefinition& Sub)
		{
			return Sub.Key == Key;
		})))
		{
			OutError = TEXT("Unknown sub-objective key.");
			return false;
		}
		bOutSatisfied = true;
		return true;
	}
	const FTerTrackedObjective* Entry = Entries.Find(FindInstance(ObjectiveId, Layer, SessionId));
	if (!Entry)
	{
		OutError = FString::Printf(TEXT("Objective '%s' is not published in this layer/session."), *ObjectiveId.ToString());
		return false;
	}
	if (Key.IsNone())
	{
		bOutSatisfied = Entry->Snapshot.State != ETerObjectiveState::InProgress;
		return true;
	}
	for (const FTerObjectiveSubSnapshot& Sub : Entry->Snapshot.SubObjectives)
	{
		if (Sub.Key == Key)
		{
			bOutSatisfied = Sub.bSatisfied;
			return true;
		}
	}
	OutError = TEXT("Unknown sub-objective key.");
	return false;
}

bool UTerObjectiveTrackerComponent::CompleteObjective(FName ObjectiveId, ETerObjectiveLayer Layer,
	FGuid SessionId, FGuid& OutInstance, FString& OutError)
{
	OutInstance.Invalidate();
	bool bSatisfied = false;
	if (bEndingPlay || !GetOwner()->HasAuthority()
		|| !QuerySatisfied(ObjectiveId, Layer, SessionId, NAME_None, bSatisfied, OutError))
	{
		return false;
	}
	if (!bSatisfied)
	{
		OutError = TEXT("Complete requires every sub-objective to be satisfied.");
		return false;
	}
	const FGuid Id = FindInstance(ObjectiveId, Layer, SessionId);
	FTerTrackedObjective* Entry = Entries.Find(Id);
	if (!Entry || Entry->Snapshot.State == ETerObjectiveState::Completed)
	{
		return true;
	}
	Entry->Snapshot.State = ETerObjectiveState::Completed;
	if (Layer == ETerObjectiveLayer::Main)
	{
		CompletedMain.Add(ObjectiveId);
	}
	OutInstance = Id;
	const FTerObjectiveChangedMessage Snapshot = Entry->Snapshot;
	StopSatisfiedObservers();
	Publish(Snapshot);
	OnChanged.Broadcast();
	return true;
}

bool UTerObjectiveTrackerComponent::GetSnapshot(FName ObjectiveId, ETerObjectiveLayer Layer,
	FGuid SessionId, FTerObjectiveChangedMessage& OutSnapshot) const
{
	if (const FTerTrackedObjective* Entry = Entries.Find(FindInstance(ObjectiveId, Layer, SessionId)))
	{
		OutSnapshot = Entry->Snapshot;
		PopulateMarkers(OutSnapshot);
		return true;
	}
	return false;
}

bool UTerObjectiveTrackerComponent::GetState(FName ObjectiveId, ETerObjectiveLayer Layer,
	FGuid SessionId, ETerObjectiveState& OutState) const
{
	if (Layer == ETerObjectiveLayer::Main && CompletedMain.Contains(ObjectiveId))
	{
		OutState = ETerObjectiveState::Completed;
		return true;
	}
	if (const FTerTrackedObjective* Entry = Entries.Find(FindInstance(ObjectiveId, Layer, SessionId)))
	{
		OutState = Entry->Snapshot.State;
		return true;
	}
	return false;
}

void UTerObjectiveTrackerComponent::StopObservers()
{
	for (auto& Pair : Entries)
	{
		for (const auto& ObserverPair : Pair.Value.Observers)
		{
			if (UTerObjectiveSignalObserver* Observer = ObserverPair.Value)
			{
				Observer->Stop();
			}
		}
		Pair.Value.Observers.Reset();
	}
}

void UTerObjectiveTrackerComponent::StopSatisfiedObservers()
{
	for (auto& Pair : Entries)
	{
		FTerTrackedObjective& Entry = Pair.Value;
		for (auto It = Entry.Observers.CreateIterator(); It; ++It)
		{
			const FName Key = It.Key();
			const FTerObjectiveSubSnapshot* Sub = Entry.Snapshot.SubObjectives.FindByPredicate([Key](const FTerObjectiveSubSnapshot& Value)
			{
				return Value.Key == Key;
			});
			if (!Sub || Sub->bSatisfied || Entry.Snapshot.State == ETerObjectiveState::Completed)
			{
				if (It.Value())
				{
					It.Value()->Stop();
				}
				It.RemoveCurrent();
			}
		}
	}
}

void UTerObjectiveTrackerComponent::RebindObservers()
{
	StopSatisfiedObservers();
	APlayerController* Player = GetPlayer();
	UAbilitySystemComponent* ASC = Player && Player->GetPawn()
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player->GetPawn()) : nullptr;
	if (!Player || !ASC || ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return;
	}
	for (auto& Pair : Entries)
	{
		FTerTrackedObjective& Entry = Pair.Value;
		const FTerObjectiveRow* Row = FindRow(Entry.Snapshot.ObjectiveId);
		if (!Row || Entry.Snapshot.State != ETerObjectiveState::InProgress)
		{
			continue;
		}
		for (const FTerObjectiveSubDefinition& Definition : Row->SubObjectives)
		{
			const FTerObjectiveSubSnapshot* Sub = Entry.Snapshot.SubObjectives.FindByPredicate([&Definition](const FTerObjectiveSubSnapshot& Value)
			{
				return Value.Key == Definition.Key;
			});
			if (!Definition.bHasCondition || !Sub || Sub->bSatisfied || Entry.Observers.Contains(Definition.Key))
			{
				continue;
			}
			UTerObjectiveSignalObserver* Observer = NewObject<UTerObjectiveSignalObserver>(this);
			Entry.Observers.Add(Definition.Key, Observer);
			if (!Observer->Start(Player, Definition.Condition,
				FSimpleDelegate::CreateUObject(this, &ThisClass::CountSignal, Pair.Key, Definition.Key), Definition.TargetId))
			{
				Entry.Observers.Remove(Definition.Key);
				UE_LOG(LogTer, Warning, TEXT("Objective '%s/%s' could not bind its signal."),
					*Entry.Snapshot.ObjectiveId.ToString(), *Definition.Key.ToString());
			}
		}
	}
}

void UTerObjectiveTrackerComponent::HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn)
{
	StopObservers();
	if (UAbilitySystemComponent* ASC = DeathASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeathHandle);
	}
	DeathASC = NewPawn ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NewPawn) : nullptr;
	if (UAbilitySystemComponent* ASC = DeathASC.Get())
	{
		DeathHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead)
			.AddUObject(this, &ThisClass::HandleDeath);
	}
	if (OldPawn != NewPawn)
	{
		ClearEvents();
	}
	RebindObservers();
}

void UTerObjectiveTrackerComponent::HandleDeath(FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		StopObservers();
		ClearEvents();
	}
	else
	{
		RebindObservers();
	}
}

void UTerObjectiveTrackerComponent::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	// PlayerState.OnPawnSet can run before Controller.Pawn changes. Bind after both agree.
	StopObservers();
	RebindObservers();
}

void UTerObjectiveTrackerComponent::Publish(FTerObjectiveChangedMessage Snapshot)
{
	Snapshot.PlayerController = GetPlayer();
	PopulateMarkers(Snapshot);
	if (Snapshot.PlayerController && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Objective_Changed, Snapshot);
	}
}

void UTerObjectiveTrackerComponent::PopulateMarkers(FTerObjectiveChangedMessage& Snapshot) const
{
	Snapshot.Markers.Reset();
	if (!Snapshot.bVisible || Snapshot.State == ETerObjectiveState::Completed)
	{
		return;
	}
	const FTerObjectiveRow* Row = FindRow(Snapshot.ObjectiveId);
	const UTerObjectiveTargetRegistry* Registry = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>();
	if (!Row || !Registry)
	{
		return;
	}
	for (const FTerObjectiveSubSnapshot& Sub : Snapshot.SubObjectives)
	{
		if (!Sub.bShowMarker || Sub.bSatisfied)
		{
			continue;
		}
		const FTerObjectiveSubDefinition* Definition = Row->SubObjectives.FindByPredicate([&Sub](const FTerObjectiveSubDefinition& Value)
		{
			return Value.Key == Sub.Key;
		});
		if (!Definition)
		{
			continue;
		}
		for (UTerObjectiveTargetComponent* Target : Registry->FindTargets(Definition->TargetId))
		{
			FTerObjectiveMarker& Marker = Snapshot.Markers.AddDefaulted_GetRef();
			Marker.RequestId = Snapshot.RequestId;
			Marker.SubObjectiveKey = Sub.Key;
			Marker.TargetId = Definition->TargetId;
			Marker.Target = Target;
			Marker.WorldLocation = Target->GetComponentLocation();
		}
	}
}

void UTerObjectiveTrackerComponent::HandleTargetsChanged()
{
	if (bEndingPlay)
	{
		return;
	}
	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (const FTerTrackedObjective* Entry = Entries.Find(Id))
		{
			Publish(Entry->Snapshot);
		}
	}
}

void UTerObjectiveTrackerComponent::RemoveEntry(FGuid InstanceId)
{
	FTerTrackedObjective Entry;
	if (!Entries.RemoveAndCopyValue(InstanceId, Entry))
	{
		return;
	}
	for (const auto& ObserverPair : Entry.Observers)
	{
		if (UTerObjectiveSignalObserver* Observer = ObserverPair.Value)
		{
			Observer->Stop();
		}
	}
	Entry.Snapshot.bVisible = false;
	Publish(Entry.Snapshot);
}

void UTerObjectiveTrackerComponent::ClearEventSession(FGuid SessionId)
{
	TArray<FGuid> Ids;
	for (const auto& Pair : Entries)
	{
		if (Pair.Value.Snapshot.Layer == ETerObjectiveLayer::Event && Pair.Value.Snapshot.SessionId == SessionId)
		{
			Ids.Add(Pair.Key);
		}
	}
	for (FGuid Id : Ids)
	{
		RemoveEntry(Id);
	}
	OnChanged.Broadcast();
}

void UTerObjectiveTrackerComponent::ClearEvents()
{
	TArray<FGuid> Ids;
	for (const auto& Pair : Entries)
	{
		if (Pair.Value.Snapshot.Layer == ETerObjectiveLayer::Event)
		{
			Ids.Add(Pair.Key);
		}
	}
	for (FGuid Id : Ids)
	{
		RemoveEntry(Id);
	}
	OnChanged.Broadcast();
}

void UTerObjectiveTrackerComponent::HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld())
	{
		ClearEvents();
		RebindObservers();
	}
}

void UTerObjectiveTrackerComponent::HandleSnapshotRequest(FGameplayTag Channel, const FTerObjectiveRequestMessage& Request)
{
	if (Request.PlayerController != GetPlayer())
	{
		return;
	}
	const FGuid RequestedId = Request.RequestId;
	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (const FTerTrackedObjective* Entry = Entries.Find(Id); Entry && (!RequestedId.IsValid() || RequestedId == Id))
		{
			Publish(Entry->Snapshot);
		}
	}
}

TArray<FGuid> UTerObjectiveTrackerComponent::BeginCompletionPresentation(FGuid InstanceId, float HoldSeconds, float FadeSeconds)
{
	const FTerTrackedObjective* Completed = Entries.Find(InstanceId);
	TArray<FGuid> Ids;
	if (!Completed || Completed->Snapshot.State != ETerObjectiveState::Completed)
	{
		return Ids;
	}
	const ETerObjectiveLayer Layer = Completed->Snapshot.Layer;
	const FGuid SessionId = Completed->Snapshot.SessionId;
	for (const auto& Pair : Entries)
	{
		const FTerObjectiveChangedMessage& Snapshot = Pair.Value.Snapshot;
		if (Snapshot.bVisible && Snapshot.Layer == Layer
			&& (Layer == ETerObjectiveLayer::Main || Snapshot.SessionId == SessionId))
		{
			if (Snapshot.State != ETerObjectiveState::Completed)
			{
				return {};
			}
			if (!Snapshot.bFadingOut)
			{
				Ids.Add(Pair.Key);
			}
		}
	}
	for (FGuid Id : Ids)
	{
		FTerObjectiveChangedMessage& Snapshot = Entries.FindChecked(Id).Snapshot;
		Snapshot.bFadingOut = true;
		Snapshot.CompletedHoldSeconds = FMath::Max(0.f, HoldSeconds);
		Snapshot.FadeOutSeconds = FMath::Max(0.f, FadeSeconds);
		Snapshot.FadeStartedAt = GetWorld()->GetTimeSeconds();
	}
	return Ids;
}

void UTerObjectiveTrackerComponent::PublishCompletionPresentation(const TArray<FGuid>& InstanceIds)
{
	// Receiver installs cancellation/timer ownership before any synchronous HUD callbacks.
	for (FGuid Id : InstanceIds)
	{
		if (const FTerTrackedObjective* Entry = Entries.Find(Id))
		{
			Publish(Entry->Snapshot);
		}
	}
}

void UTerObjectiveTrackerComponent::EndCompletionPresentation(const TArray<FGuid>& InstanceIds)
{
	for (FGuid Id : InstanceIds)
	{
		if (const FTerTrackedObjective* Entry = Entries.Find(Id);
			Entry && Entry->Snapshot.State == ETerObjectiveState::Completed)
		{
			// Keep event completion until Release so re-publication in the same session stays a no-op.
			// Main completion is additionally persisted in CompletedMain.
			FTerObjectiveChangedMessage& Snapshot = Entries.FindChecked(Id).Snapshot;
			Snapshot.bVisible = false;
			Snapshot.bFadingOut = false;
			Publish(Snapshot);
		}
	}
	OnChanged.Broadcast();
}
