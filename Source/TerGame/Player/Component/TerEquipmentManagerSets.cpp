#include "Player/Component/TerEquipmentManagerComponent.h"
#include "AbilitySystemComponent.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

void UTerEquipmentManagerComponent::RegisterEffectRuntime(UTerEquipmentEffectRuntime* Runtime)
{
	EffectRuntimes.AddUnique(Runtime);
}

void UTerEquipmentManagerComponent::UnregisterEffectRuntime(UTerEquipmentEffectRuntime* Runtime)
{
	EffectRuntimes.Remove(Runtime);
}

int32 UTerEquipmentManagerComponent::CountOwnedEffectStacks(UAbilitySystemComponent* Target,
                                                            FActiveGameplayEffectHandle Handle) const
{
	int32 Count = 0;
	for (const auto& Runtime : EffectRuntimes) if (Runtime) Count += Runtime->CountContributedStacks(Target, Handle);
	return Count;
}

bool UTerEquipmentManagerComponent::ValidateSetDefinitions(const TArray<const UTerItemDefinition*>& Definitions,
                                                           FString& Error) const
{
	TMap<FGameplayTag, const UTerEquipmentSetDefinition*> Sets;
	const auto* PS = Cast<ATerPlayerState>(GetOwner());
	auto* ASC = PS ? PS->GetAbilitySystemComponent() : nullptr;
	for (const auto* Definition : Definitions)
	{
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
		if (!Fragment) continue;
		if (!Fragment->ValidateSetMembership(*Definition, Error)) return false;
		const auto* Set = Fragment->SetDefinition.Get();
		if (!Set) continue;
		if (const auto* Existing = Sets.Find(Set->SetTag))
		{
			if (*Existing != Set)
			{
				Error = TEXT("One set tag references conflicting set definitions.");
				return false;
			}
			continue;
		}
		Sets.Add(Set->SetTag, Set);
		for (int32 Index = 0; Index < Set->Stages.Num(); ++Index)
		{
			TArray<FGameplayEffectSpecHandle> Specs;
			if (!ASC || !Set->GetEffectSource(Index).BuildEffectSpecs(*ASC, nullptr, Specs, Error)) return false;
		}
	}
	return true;
}

void UTerEquipmentManagerComponent::ClearSetEffects()
{
	const auto Old = MoveTemp(SetRuntimes);
	SetRuntimes.Reset();
	SetSummaries.Reset();
	for (const auto& Stage : Old) if (Stage.Runtime) Stage.Runtime->RemoveEquipmentEffects();
}

void UTerEquipmentManagerComponent::FlushEquipmentChanges()
{
	if (MutationDepth || bFlushingChanges || bEndingEquipment) return;
	TGuardValue<bool> Guard(bFlushingChanges, true);
	while (!bEndingEquipment && (bSetsDirty || !QueuedChanges.IsEmpty() || !PendingPassiveGrants.IsEmpty()))
	{
		if (bSetsDirty)
		{
			bSetsDirty = false;
			RecalculateSets();
			if (bSetsDirty) continue;
		}
		if (!PendingPassiveGrants.IsEmpty())
		{
			const auto Instance = PendingPassiveGrants[0];
			PendingPassiveGrants.RemoveAt(0);
			bool bCommitted = false;
			for (const auto& Pair : EquipmentInstances) bCommitted |= Pair.Value == Instance;
			const auto* Definition = bCommitted && Instance ? Instance->GetSourceItemDefinition() : nullptr;
			const auto* Effects = Definition ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
			if (Effects) Instance->GrantPassiveAbilities(*Effects);
			continue;
		}
		const auto Messages = MoveTemp(QueuedChanges);
		QueuedChanges.Reset();
		for (const auto& Message : Messages)
		{
			if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
				UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerItemTags::Message_EquipmentChanged, Message);
		}
	}
}

void UTerEquipmentManagerComponent::RecalculateSets()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	auto* PS = Cast<ATerPlayerState>(GetOwner());
	auto* ASC = PS ? PS->GetAbilitySystemComponent() : nullptr;
	if (!ASC) return;
	const uint32 Revision = EquipmentRevision;
	TArray<UTerEquipmentSetDefinition*> Definitions;
	TMap<FGameplayTag, TSet<FName>> Members;
	for (const auto& Pair : EquipmentInstances)
	{
		const auto* Definition = Pair.Value ? Pair.Value->GetSourceItemDefinition() : nullptr;
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
		if (!Fragment || !Fragment->SetDefinition) continue;
		Definitions.AddUnique(Fragment->SetDefinition);
		Members.FindOrAdd(Fragment->SetDefinition->SetTag).Add(Definition->GetRowName());
	}
	auto IsDesired = [&Definitions, &Members](const FTerEquipmentSetRuntimeRecord& Record)
	{
		const auto* Definition = Record.Definition.Get();
		return Definition && Definitions.Contains(Definition) && Definition->Stages.IsValidIndex(Record.StageIndex) &&
			Members.FindChecked(Definition->SetTag).Num() >= Definition->Stages[Record.StageIndex].RequiredCount;
	};
	TArray<FTerEquipmentSetRuntimeRecord> Removed;
	for (int32 Index = SetRuntimes.Num() - 1; Index >= 0; --Index)
		if (!IsDesired(SetRuntimes[Index]))
		{
			Removed.Add(SetRuntimes[Index]);
			SetRuntimes.RemoveAt(Index);
		}
	for (const auto& Record : Removed) if (Record.Runtime) Record.Runtime->RemoveEquipmentEffects();
	if (Revision != EquipmentRevision || bEndingEquipment) return;
	for (auto* Definition : Definitions)
	{
		for (int32 Index = 0; Index < Definition->Stages.Num(); ++Index)
		{
			if (Members.FindChecked(Definition->SetTag).Num() < Definition->Stages[Index].RequiredCount ||
				SetRuntimes.ContainsByPredicate([Definition, Index](const auto& Record)
				{
					return Record.Definition == Definition && Record.StageIndex == Index;
				}))
				continue;
			auto* Runtime = NewObject<UTerEquipmentEffectRuntime>(this);
			auto Source = Definition->GetEffectSource(Index);
			Runtime->Initialize(this, Source, Runtime);
			FTerEquipmentSetRuntimeRecord Record;
			Record.Definition = Definition;
			Record.StageIndex = Index;
			Record.Runtime = Runtime;
			SetRuntimes.Add(Record);
			TArray<FGameplayEffectSpecHandle> Specs;
			FString Error;
			bool bApplied = Source.BuildEffectSpecs(*ASC, Runtime, Specs, Error) && Runtime->ApplyEffects(ASC, Specs);
			if (Revision != EquipmentRevision || bEndingEquipment)
			{
				SetRuntimes.RemoveAll([Runtime](const auto& R) { return R.Runtime == Runtime; });
				Runtime->RemoveEquipmentEffects();
				return;
			}
			if (bApplied)
			{
				Runtime->StartEventSubscriptions();
				Runtime->GrantPassiveAbilities();
			}
			else
			{
				Runtime->RemoveEquipmentEffects();
				for (auto& R : SetRuntimes) if (R.Runtime == Runtime) R.Runtime = nullptr;
				UE_LOG(LogTer, Warning,
				       TEXT("Set '%s' stage %d failed; eligible but inactive until the stage is re-entered: %s"),
				       *Definition->SetTag.ToString(), Definition->Stages[Index].RequiredCount, *Error);
			}
			if (Revision != EquipmentRevision || bEndingEquipment) return;
		}
	}
	SetSummaries.Reset();
	Definitions.Sort([](const auto& A, const auto& B) { return A.SetTag.ToString() < B.SetTag.ToString(); });
	for (const auto* Definition : Definitions)
	{
		auto Summary = Definition->MakeSummary(Members.FindChecked(Definition->SetTag).Num());
		for (const auto& Record : SetRuntimes)
			if (Record.Definition == Definition && Summary.Stages.IsValidIndex(Record.StageIndex))
				Summary.Stages[Record.StageIndex].bActive = Record.Runtime && Record.Runtime->IsActive();
		SetSummaries.Add(MoveTemp(Summary));
	}
}
