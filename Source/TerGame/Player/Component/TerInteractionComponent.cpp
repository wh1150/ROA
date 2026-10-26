#include "Player/Component/TerInteractionComponent.h"

#include "Character/TerCharacter.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/TerInteractable.h"
#include "Physics/TerPhysics.h"
#include "Player/TerPlayerTags.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#if !UE_BUILD_SHIPPING
namespace TerInteractionComponentPrivate
{
	TAutoConsoleVariable<int32> CVarInteractionDebugOverlay(
		TEXT("ter.Interaction.DebugOverlay"),
		1,
		TEXT("Draw the local player's interaction candidates, selection, wheel input, and refresh counters."));
}
#endif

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
#if !UE_BUILD_SHIPPING
	if (GEngine) GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
#endif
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
#if !UE_BUILD_SHIPPING
	LastDebugWheelDirection = Direction;
#endif
	BroadcastPrompt();
#if !UE_BUILD_SHIPPING
	DrawDebugOverlay();
#endif
}

void UTerInteractionComponent::RefreshOptions()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerInteraction_RefreshOptions);
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Character || !World) return;
#if !UE_BUILD_SHIPPING
	++DebugRefreshCount;
#endif
	if (!IsLocallyControlledCharacter())
	{
		const bool bHadVisiblePrompt = !Options.IsEmpty() || (bHasBroadcastPrompt && LastPromptMessage.TotalOptionCount > 0);
		Options.Reset();
		SelectedIndex = INDEX_NONE;
		WindowOffset = 0;
		if (bHadVisiblePrompt) BroadcastPrompt(true);
#if !UE_BUILD_SHIPPING
		DrawDebugOverlay();
#endif
		return;
	}
	const TWeakObjectPtr<AActor> PreviousTarget = GetSelectedOption() ? GetSelectedOption()->Target.Get() : nullptr;
	const TWeakObjectPtr<UTerInteractionAction> PreviousAction = GetSelectedOption() ? GetSelectedOption()->Action.Get() : nullptr;
	OverlapScratch.Reset();
	auto& Overlaps = OverlapScratch;
	FCollisionObjectQueryParams Query;
	Query.AddObjectTypesToQuery(TerObjectType::Interactable);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteraction), false, Character);
	World->OverlapMultiByObjectType(Overlaps, Character->GetActorLocation(), FQuat::Identity, Query, FCollisionShape::MakeSphere(SearchRadius), Params);
	PendingOptions.Reset();
	ProcessedTargets.Reset();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || ProcessedTargets.Contains(Target)
			|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass())) continue;
		ProcessedTargets.Add(Target);
		TargetOptions.Reset();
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
		PendingOptions.Append(MoveTemp(TargetOptions));
	}
	UpdateSortedOptions(Character->GetActorLocation());
	SelectedIndex = Options.IndexOfByPredicate([PreviousTarget, PreviousAction](const FTerInteractionOption& Option)
	{
		return Option.Target == PreviousTarget.Get() && Option.Action == PreviousAction.Get();
	});
	if (SelectedIndex == INDEX_NONE && !Options.IsEmpty()) SelectedIndex = 0;
	WindowOffset = FMath::Clamp(SelectedIndex - 4, 0, FMath::Max(0, Options.Num() - 5));
	BroadcastPrompt();
#if !UE_BUILD_SHIPPING
	DrawDebugOverlay();
#endif
}

void UTerInteractionComponent::UpdateSortedOptions(const FVector& Location)
{
	// Providers are still queried: CanInteract/CanExecute may change without movement.
	// Reuse the permutation only while every comparator input is unchanged.
	bool bSortChanged = SortKeys.Num() != PendingOptions.Num();
	SortKeys.SetNum(PendingOptions.Num(), EAllowShrinking::No);
	for (int32 Index = 0; Index < PendingOptions.Num(); ++Index)
	{
		const auto& Option = PendingOptions[Index];
		const float Distance = FVector::DistSquared(Location, Option.Target ? Option.Target->GetActorLocation() : Location);
		auto& Key = SortKeys[Index];
		bSortChanged |= Key.Priority != Option.Priority || Key.Distance != Distance || Key.StableId != Option.StableId;
		Key = {Option.Priority, Distance, Option.StableId};
	}
	if (bSortChanged)
	{
		SortedIndices.SetNum(PendingOptions.Num(), EAllowShrinking::No);
		for (int32 Index = 0; Index < SortedIndices.Num(); ++Index) { SortedIndices[Index] = Index; }
		SortedIndices.Sort([this](int32 LeftIndex, int32 RightIndex)
		{
			const auto& Left = SortKeys[LeftIndex];
			const auto& Right = SortKeys[RightIndex];
			if (Left.Priority != Right.Priority) return Left.Priority > Right.Priority;
			if (!FMath::IsNearlyEqual(Left.Distance, Right.Distance)) return Left.Distance < Right.Distance;
			return Left.StableId.LexicalLess(Right.StableId);
		});
	}
	Options.Reset();
	for (const int32 Index : SortedIndices) { Options.Add(MoveTemp(PendingOptions[Index])); }
	PendingOptions.Reset();
	TargetOptions.Reset();
	OverlapScratch.Reset();
	ProcessedTargets.Reset();}

bool UTerInteractionComponent::IsCurrentOptionValid(const FTerInteractionOption& Option) const
{
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	AActor* Target = Option.Target.Get();
	UWorld* World = GetWorld();
	if (!IsLocallyControlledCharacter() || !Character || !World || !IsValid(Target)
		|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass())) return false;

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Query;
	Query.AddObjectTypesToQuery(TerObjectType::Interactable);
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
#if !UE_BUILD_SHIPPING
	++DebugPromptBroadcastCount;
#endif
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

#if !UE_BUILD_SHIPPING
void UTerInteractionComponent::DrawDebugOverlay()
{
	if (!GEngine)
	{
		return;
	}

	const uint64 MessageKey = reinterpret_cast<uint64>(this);
	if (!bShowDebug || TerInteractionComponentPrivate::CVarInteractionDebugOverlay.GetValueOnGameThread() == 0 || !IsLocallyControlledCharacter())
	{
		GEngine->RemoveOnScreenDebugMessage(MessageKey);
		return;
	}

	const TCHAR* WheelText = LastDebugWheelDirection < 0
		? TEXT("Up (-1)")
		: LastDebugWheelDirection > 0 ? TEXT("Down (+1)") : TEXT("None");
	FString Text = FString::Printf(
		TEXT("INTERACTION DEBUG | Refresh:%d Broadcast:%d | Options:%d Selected:%d Window:%d | Last Wheel:%s"),
		DebugRefreshCount,
		DebugPromptBroadcastCount,
		Options.Num(),
		SelectedIndex,
		WindowOffset,
		WheelText);

	const AActor* OwnerActor = GetOwner();
	for (int32 Index = WindowOffset; Index < FMath::Min(WindowOffset + 5, Options.Num()); ++Index)
	{
		const FTerInteractionOption& Option = Options[Index];
		const AActor* Target = Option.Target.Get();
		const float Distance = OwnerActor && Target
			? FVector::Distance(OwnerActor->GetActorLocation(), Target->GetActorLocation())
			: 0.0f;
		Text += FString::Printf(
			TEXT("\n%s [%d] %s | %s | Priority:%d Distance:%.0f"),
			Index == SelectedIndex ? TEXT(">") : TEXT(" "),
			Index,
			*GetNameSafe(Target),
			*Option.Prompt.ToString(),
			Option.Priority,
			Distance);
	}

	if (Options.IsEmpty())
	{
		Text += TEXT("\n  <No interaction candidates>");
	}

	GEngine->AddOnScreenDebugMessage(MessageKey, 0.2f, FColor::Cyan, Text, false);
}
#endif
