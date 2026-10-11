#include "Player/Component/TerInteractionComponent.h"

#include "Character/TerCharacter.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/TerInteractable.h"
#include "Player/TerPlayerTags.h"

UTerInteractionComponent::UTerInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->IsA<ATerCharacter>() && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(RefreshTimer, this, &ThisClass::RefreshOptions, 0.1f, true);
		RefreshOptions();
	}
}

void UTerInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
	Options.Reset();
	SelectedIndex = INDEX_NONE;
	WindowOffset = 0;
	BroadcastPrompt(true);
	Super::EndPlay(EndPlayReason);
}

const FTerInteractionOption* UTerInteractionComponent::GetSelectedOption() const
{
	return Options.IsValidIndex(SelectedIndex) ? &Options[SelectedIndex] : nullptr;
}

void UTerInteractionComponent::CycleSelection(const int32 Direction)
{
	if (Options.IsEmpty() || Direction == 0) return;
	SelectedIndex = (SelectedIndex + Direction + Options.Num()) % Options.Num();
	WindowOffset = FMath::Clamp(SelectedIndex - 4, 0, FMath::Max(0, Options.Num() - 5));
	BroadcastPrompt();
}

void UTerInteractionComponent::RefreshOptions()
{
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Character || !World) return;
	if (!IsLocallyControlledCharacter())
	{
		const bool bHadVisiblePrompt = !Options.IsEmpty() || (bHasBroadcastPrompt && LastPromptMessage.TotalOptionCount > 0);
		Options.Reset();
		SelectedIndex = INDEX_NONE;
		WindowOffset = 0;
		if (bHadVisiblePrompt) BroadcastPrompt(true);
		return;
	}
	const TWeakObjectPtr<AActor> PreviousTarget = GetSelectedOption() ? GetSelectedOption()->Target.Get() : nullptr;
	const TWeakObjectPtr<UTerInteractionAction> PreviousAction = GetSelectedOption() ? GetSelectedOption()->Action.Get() : nullptr;
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Query;
	Query.AddObjectTypesToQuery(ECC_WorldStatic);
	Query.AddObjectTypesToQuery(ECC_WorldDynamic);
	Query.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteraction), false, Character);
	World->OverlapMultiByObjectType(Overlaps, Character->GetActorLocation(), FQuat::Identity, Query, FCollisionShape::MakeSphere(SearchRadius), Params);
	Options.Reset();
	TSet<TObjectPtr<AActor>> ProcessedTargets;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || ProcessedTargets.Contains(Target)
			|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass())) continue;
		ProcessedTargets.Add(Target);
		TArray<FTerInteractionOption> TargetOptions;
		ITerInteractable::Execute_GetInteractionOptions(Target, Character, TargetOptions);
		for (int32 OptionIndex = 0; OptionIndex < TargetOptions.Num(); ++OptionIndex)
		{
			FTerInteractionOption& Option = TargetOptions[OptionIndex];
			Option.Target = Target;
			if (Option.StableId.IsNone())
			{
				Option.StableId = FName(*FString::Printf(TEXT("%s:%s"), *Target->GetPathName(),
					Option.Action ? *Option.Action->GetName() : *FString::FromInt(OptionIndex)));
			}
		}
		Options.Append(MoveTemp(TargetOptions));
	}
	Options.Sort([Location = Character->GetActorLocation()](const FTerInteractionOption& Left, const FTerInteractionOption& Right)
	{
		if (Left.Priority != Right.Priority) return Left.Priority > Right.Priority;
		const float LeftDistance = FVector::DistSquared(Location, Left.Target ? Left.Target->GetActorLocation() : Location);
		const float RightDistance = FVector::DistSquared(Location, Right.Target ? Right.Target->GetActorLocation() : Location);
		if (!FMath::IsNearlyEqual(LeftDistance, RightDistance)) return LeftDistance < RightDistance;
		return Left.StableId.LexicalLess(Right.StableId);
	});
	SelectedIndex = Options.IndexOfByPredicate([PreviousTarget, PreviousAction](const FTerInteractionOption& Option)
	{
		return Option.Target == PreviousTarget.Get() && Option.Action == PreviousAction.Get();
	});
	if (SelectedIndex == INDEX_NONE && !Options.IsEmpty()) SelectedIndex = 0;
	WindowOffset = FMath::Clamp(SelectedIndex - 4, 0, FMath::Max(0, Options.Num() - 5));
	BroadcastPrompt();
}

bool UTerInteractionComponent::IsCurrentOptionValid(const FTerInteractionOption& Option) const
{
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	AActor* Target = Option.Target.Get();
	UWorld* World = GetWorld();
	if (!IsLocallyControlledCharacter() || !Character || !World || !IsValid(Target)
		|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass())) return false;

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Query;
	Query.AddObjectTypesToQuery(ECC_WorldStatic);
	Query.AddObjectTypesToQuery(ECC_WorldDynamic);
	Query.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteractionValidation), false, Character);
	World->OverlapMultiByObjectType(Overlaps, Character->GetActorLocation(), FQuat::Identity, Query, FCollisionShape::MakeSphere(SearchRadius), Params);
	if (!Overlaps.ContainsByPredicate([Target](const FOverlapResult& Overlap) { return Overlap.GetActor() == Target; })) return false;

	TArray<FTerInteractionOption> CurrentOptions;
	ITerInteractable::Execute_GetInteractionOptions(Target, Character, CurrentOptions);
	return CurrentOptions.ContainsByPredicate([&Option](const FTerInteractionOption& Current)
	{
		return Current.Target == Option.Target && Current.Action == Option.Action && Current.StableId == Option.StableId;
	});
}

bool UTerInteractionComponent::IsLocallyControlledCharacter() const
{
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	return Character && Character->IsLocallyControlled();
}

void UTerInteractionComponent::BroadcastPrompt(const bool bForceClear)
{
	if ((!bForceClear && !IsLocallyControlledCharacter()) || !GetWorld() || !UGameplayMessageSubsystem::HasInstance(this)) return;
	FTerInteractionPromptMessage Message;
	if (!bForceClear)
	{
		Message.SelectedIndex = SelectedIndex;
		Message.WindowOffset = WindowOffset;
		Message.TotalOptionCount = Options.Num();
		for (int32 Index = WindowOffset; Index < FMath::Min(WindowOffset + 5, Options.Num()); ++Index)
		{
			const FTerInteractionOption& Option = Options[Index];
			FTerInteractionPromptEntry& Entry = Message.Entries.AddDefaulted_GetRef();
			Entry.Target = Option.Target;
			Entry.Prompt = Option.Prompt;
			Entry.HoldDuration = Option.HoldDuration;
			Entry.bSelected = Index == SelectedIndex;
		}
	}
	if (bHasBroadcastPrompt && IsPromptUnchanged(Message)) return;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	LastPromptMessage = Message;
	bHasBroadcastPrompt = true;
}

bool UTerInteractionComponent::IsPromptUnchanged(const FTerInteractionPromptMessage& Message) const
{
	if (LastPromptMessage.SelectedIndex != Message.SelectedIndex
		|| LastPromptMessage.WindowOffset != Message.WindowOffset
		|| LastPromptMessage.TotalOptionCount != Message.TotalOptionCount
		|| LastPromptMessage.Entries.Num() != Message.Entries.Num()) return false;

	for (int32 Index = 0; Index < Message.Entries.Num(); ++Index)
	{
		const FTerInteractionPromptEntry& Previous = LastPromptMessage.Entries[Index];
		const FTerInteractionPromptEntry& Current = Message.Entries[Index];
		if (Previous.Target != Current.Target || !Previous.Prompt.EqualTo(Current.Prompt)
			|| !FMath::IsNearlyEqual(Previous.HoldDuration, Current.HoldDuration) || Previous.bSelected != Current.bSelected) return false;
	}
	return true;
}
