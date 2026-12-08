#include "Player/Component/TerInteractionComponent.h"

#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/TerInteractable.h"
#include "Interaction/TerInteractionDisplayBounds.h"
#include "Physics/TerPhysics.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerController.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#endif

namespace TerInteractionComponentPrivate
{
	bool IsInCombat(const ATerCharacter* Character)
	{
		const UAbilitySystemComponent* ASC = Character ? Character->GetAbilitySystemComponent() : nullptr;
		return ASC && ASC->HasMatchingGameplayTag(TerPlayerTags::State_InCombat);
	}

	void QueryInteractionOverlaps(const UWorld& World, const UCapsuleComponent* Capsule,
		const FCollisionQueryParams& Params, TArray<FOverlapResult>& Overlaps)
	{
		if (!Capsule)
		{
			return;
		}

		FCollisionObjectQueryParams ObjectQuery;
		ObjectQuery.AddObjectTypesToQuery(TerObjectType::Interactable);
		World.OverlapMultiByObjectType(
			Overlaps,
			Capsule->GetComponentLocation(),
			Capsule->GetComponentQuat(),
			ObjectQuery,
			Capsule->GetCollisionShape(),
			Params);
	}

#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarInteractionDebugDraw(
		TEXT("ter.Interaction.DebugDraw"),
		0,
		TEXT("Draw the local interaction capsule, approach plans, and rejected Points candidates."));

	TAutoConsoleVariable<int32> CVarInteractionDebugOverlay(
		TEXT("ter.Interaction.DebugOverlay"),
		1,
		TEXT("Draw the local player's interaction candidates, selection, wheel input, and refresh counters."));
#endif
}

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
		PromptRequestListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Interaction_PromptRequest, this, &ThisClass::HandlePromptRequest);
		RefreshOptions();
	}
}

void UTerInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
	PromptRequestListener.Unregister();
	NearbyTargets.Reset();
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
	if (!Options.IsValidIndex(SelectedIndex) || Direction == 0) return;
	const AActor* Target = Options[SelectedIndex].Target;
	// 화면 중앙 대상은 유지하고, 휠은 그 대상이 제공하는 복수 옵션만 순환한다.
	for (int32 Step = 1; Step <= Options.Num(); ++Step)
	{
		const int32 Index = (SelectedIndex + (Direction > 0 ? Step : -Step) + Options.Num()) % Options.Num();
		if (Options[Index].Target == Target)
		{
			SelectedIndex = Index;
			break;
		}
	}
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
	if (!Character->IsLocallyControlled())
	{
		const bool bHadVisiblePrompt = !NearbyTargets.IsEmpty()
			|| (bHasBroadcastPrompt && !LastPromptMessage.NearbyTargets.IsEmpty());
		NearbyTargets.Reset();
		Options.Reset();
		SelectedIndex = INDEX_NONE;
		WindowOffset = 0;
		if (bHadVisiblePrompt) BroadcastPrompt(true);
#if !UE_BUILD_SHIPPING
		DrawDebugOverlay();
#endif
		return;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
#if !UE_BUILD_SHIPPING
	if (Capsule && Character->IsPlayerControlled()
		&& TerInteractionComponentPrivate::CVarInteractionDebugDraw.GetValueOnGameThread() != 0)
	{
		DrawDebugCapsule(
			World,
			Capsule->GetComponentLocation(),
			Capsule->GetScaledCapsuleHalfHeight(),
			Capsule->GetScaledCapsuleRadius(),
			Capsule->GetComponentQuat(),
			FColor::Cyan,
			false,
			0.12f);
	}
#endif
	const TWeakObjectPtr<AActor> PreviousTarget = GetSelectedOption() ? GetSelectedOption()->Target.Get() : nullptr;
	const TWeakObjectPtr<UTerInteractionAction> PreviousAction = GetSelectedOption() ? GetSelectedOption()->Action.Get() : nullptr;
	OverlapScratch.Reset();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteraction), false, Character);
	TerInteractionComponentPrivate::QueryInteractionOverlaps(*World, Capsule, Params, OverlapScratch);

	PendingOptions.Reset();
	ProcessedTargets.Reset();
	NearbyTargets.Reset();

	for (const FOverlapResult& Overlap : OverlapScratch)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || ProcessedTargets.Contains(Target)
			|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
		{
			continue;
		}

		ProcessedTargets.Add(Target);
		TargetOptions.Reset();
		ITerInteractable::Execute_GetInteractionOptions(Target, Character, TargetOptions);
		if (TargetOptions.IsEmpty())
		{
			continue;
		}

		NearbyTargets.Add(Target);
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
	SelectedIndex = FindScreenCenteredOption();
	WindowOffset = FMath::Clamp(SelectedIndex - 4, 0, FMath::Max(0, Options.Num() - 5));
	BroadcastPrompt();
#if !UE_BUILD_SHIPPING
	DrawDebugOverlay();
#endif
}

int32 UTerInteractionComponent::FindScreenCenteredOption() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Player) return INDEX_NONE;
	int32 Width = 0;
	int32 Height = 0;
	Player->GetViewportSize(Width, Height);
	if (Width <= 0 || Height <= 0) return INDEX_NONE;
	const FVector2D Center(Width * 0.5f, Height * 0.5f);
	float BestDistance = TNumericLimits<float>::Max();
	int32 BestIndex = INDEX_NONE;
	// 판정은 기존 0.1초 후보 갱신에서 수행한다. UI와 F 실행이 동일한 선택을 사용한다.
	for (AActor* Target : NearbyTargets)
	{
		const int32 OptionIndex = Options.IndexOfByPredicate(
			[Target](const FTerInteractionOption& Option) { return Option.Target == Target; });
		if (OptionIndex == INDEX_NONE || !IsValid(Target))
		{
			continue;
		}

		const FVector Origin = GetInteractionDisplayBounds(*Target).GetCenter();
		FVector2D Screen;
		if (!Player->ProjectWorldLocationToScreen(Origin, Screen)
			|| Screen.X < 0 || Screen.X > Width || Screen.Y < 0 || Screen.Y > Height) continue;
		const float Distance = FVector2D::DistSquared(Screen, Center);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			BestIndex = Options.IsValidIndex(SelectedIndex) && Options[SelectedIndex].Target == Target
				? SelectedIndex : OptionIndex;
		}
	}
	return BestIndex;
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
	if (!Character || !Character->IsLocallyControlled() || !World
		|| TerInteractionComponentPrivate::IsInCombat(Character) || !IsValid(Target)
		|| !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		return false;
	}

	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteractionValidation), false, Character);
	TerInteractionComponentPrivate::QueryInteractionOverlaps(*World, Character->GetCapsuleComponent(), Params, Overlaps);

	const bool bOverlapsTarget = Overlaps.ContainsByPredicate([Target](const FOverlapResult& Overlap)
	{
		return Overlap.GetActor() == Target;
	});
	if (!bOverlapsTarget)
	{
		return false;
	}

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

void UTerInteractionComponent::HandlePromptRequest(
	FGameplayTag Channel, const FTerInteractionPromptRequest& Request)
{
	if (Request.PlayerController && Request.PlayerController->GetPawn() == GetOwner())
	{
		BroadcastPrompt(false, true);
	}
}

void UTerInteractionComponent::BroadcastPrompt(const bool bForceClear, const bool bForceBroadcast)
{
	if ((!bForceClear && !IsLocallyControlledCharacter()) || !GetWorld() || !UGameplayMessageSubsystem::HasInstance(this)) return;
	FTerInteractionPromptMessage Message;
	Message.SourcePawn = Cast<APawn>(GetOwner());
	const ATerPlayerController* Player = Message.SourcePawn
		? Cast<ATerPlayerController>(Message.SourcePawn->GetController()) : nullptr;
	const UTerLockOnComponent* LockOn = GetOwner()->FindComponentByClass<UTerLockOnComponent>();
	const bool bInCombat = TerInteractionComponentPrivate::IsInCombat(Cast<ATerCharacter>(Message.SourcePawn));
	Message.bPresentationSuppressed = (Player && Player->IsInventoryOpen())
		|| (!bInCombat && LockOn && LockOn->IsLockedOn());
	if (!bForceClear)
	{
		const FTerInteractionOption* Selected = GetSelectedOption();
		for (AActor* Target : NearbyTargets)
		{
			FTerInteractionPromptEntry& Entry = Message.NearbyTargets.AddDefaulted_GetRef();
			Entry.Target = Target;
			const FTerInteractionOption* Option = Selected && Selected->Target == Target ? Selected
				: Options.FindByPredicate([Target](const FTerInteractionOption& Item) { return Item.Target == Target; });
			if (Option)
			{
				Entry.Prompt = Option->Prompt;
				Entry.ActionText = Option->Action ? Option->Action->GetVerb() : Option->Prompt;
				if (const auto* Scannable = Target->FindComponentByClass<UTerScannableComponent>())
				{
					Entry.Description = Scannable->GetScannableInfo().Description;
				}
				Entry.HoldDuration = Option->HoldDuration;
				Entry.bCanInteract = !bInCombat;
				Entry.bSelected = Option == Selected;
			}
		}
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
			Entry.bCanInteract = !bInCombat;
		}
	}
	if (!bForceBroadcast && bHasBroadcastPrompt && IsPromptUnchanged(Message)) return;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	LastPromptMessage = Message;
	bHasBroadcastPrompt = true;
#if !UE_BUILD_SHIPPING
	++DebugPromptBroadcastCount;
#endif
}

bool UTerInteractionComponent::IsPromptUnchanged(const FTerInteractionPromptMessage& Message) const
{
	if (LastPromptMessage.SourcePawn != Message.SourcePawn
		|| LastPromptMessage.bPresentationSuppressed != Message.bPresentationSuppressed
		|| LastPromptMessage.NearbyTargets.Num() != Message.NearbyTargets.Num()
		|| LastPromptMessage.SelectedIndex != Message.SelectedIndex
		|| LastPromptMessage.WindowOffset != Message.WindowOffset
		|| LastPromptMessage.TotalOptionCount != Message.TotalOptionCount
		|| LastPromptMessage.Entries.Num() != Message.Entries.Num()) return false;
	for (const FTerInteractionPromptEntry& Current : Message.NearbyTargets)
	{
		const FTerInteractionPromptEntry* Previous = LastPromptMessage.NearbyTargets.FindByPredicate(
			[&Current](const FTerInteractionPromptEntry& Entry) { return Entry.Target == Current.Target; });
		if (!Previous || !Previous->Prompt.EqualTo(Current.Prompt)
			|| !Previous->ActionText.EqualTo(Current.ActionText) || !Previous->Description.EqualTo(Current.Description)
			|| Previous->bCanInteract != Current.bCanInteract || Previous->bSelected != Current.bSelected
			|| !FMath::IsNearlyEqual(Previous->HoldDuration, Current.HoldDuration)) return false;
	}

	for (int32 Index = 0; Index < Message.Entries.Num(); ++Index)
	{
		const FTerInteractionPromptEntry& Previous = LastPromptMessage.Entries[Index];
		const FTerInteractionPromptEntry& Current = Message.Entries[Index];
		if (Previous.Target != Current.Target || !Previous.Prompt.EqualTo(Current.Prompt)
			|| !FMath::IsNearlyEqual(Previous.HoldDuration, Current.HoldDuration)
			|| Previous.bSelected != Current.bSelected || Previous.bCanInteract != Current.bCanInteract)
		{
			return false;
		}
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
