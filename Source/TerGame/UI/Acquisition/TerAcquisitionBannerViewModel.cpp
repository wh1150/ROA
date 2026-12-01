#include "UI/Acquisition/TerAcquisitionBannerViewModel.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_UI.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemGradeStyleLibrary.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "UI/Acquisition/TerAcquisitionBannerSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerViewModel)

#define LOCTEXT_NAMESPACE "TerAcquisitionBanner"

namespace TerAcquisitionBannerViewModelPrivate
{
	ETerAcquisitionBannerKind ResolveKind(
		const UTerItemDefinition& Definition,
		const UTerAcquisitionBannerSettings& Settings)
	{
		if (const UTerItemFragment_UI* Fragment = Definition.FindFragment<UTerItemFragment_UI>())
		{
			if (Fragment->AcquisitionBannerOverride == ETerAcquisitionBannerOverride::Major)
			{
				return ETerAcquisitionBannerKind::Major;
			}
			if (Fragment->AcquisitionBannerOverride == ETerAcquisitionBannerOverride::Minor)
			{
				return ETerAcquisitionBannerKind::Minor;
			}
		}

		for (FGameplayTag Category = Definition.ItemCategory; Category.IsValid(); Category = Category.RequestDirectParent())
		{
			if (const ETerAcquisitionBannerKind* Rule = Settings.CategoryRules.Find(Category))
			{
				return *Rule;
			}
		}

		return ETerAcquisitionBannerKind::Minor;
	}

	FTerAcquisitionBannerEntry MakeEntry(
		const UObject* WorldContextObject,
		const UTerItemDefinition& Definition,
		int32 Quantity)
	{
		FTerAcquisitionBannerEntry Entry;
		Entry.DisplayName = Definition.GetDisplayName();
		Entry.Description = Definition.GetDescription();
		Entry.Quantity = Quantity;
		Entry.Grade = Definition.GetGrade();
		Entry.GradeName = UTerItemGradeStyleLibrary::GetGradeName(WorldContextObject, Entry.Grade);
		Entry.GradeColor = UTerItemGradeStyleLibrary::GetGradeColor(WorldContextObject, Entry.Grade);

		if (const UTerItemFragment_UI* Fragment = Definition.FindFragment<UTerItemFragment_UI>())
		{
			Entry.Icon = Fragment->Icon;
		}

		return Entry;
	}
}

void UTerAcquisitionBannerViewModel::StartListening(
	APlayerController* PlayerController,
	const UTerAcquisitionBannerSettings& BannerSettings,
	ETerAcquisitionBannerKind InKind)
{
	StopListening();

	if (!PlayerController || !PlayerController->GetLocalPlayer() || !PlayerController->GetWorld()
		|| !UGameplayMessageSubsystem::HasInstance(PlayerController))
	{
		return;
	}

	OwnerController = PlayerController;
	TimerWorld = PlayerController->GetWorld();
	Settings = &BannerSettings;
	Kind = InKind;
	AcquisitionListener = UGameplayMessageSubsystem::Get(PlayerController).RegisterListener(
		TerItemTags::Message_Acquired, this, &ThisClass::HandleAcquisition);
}

void UTerAcquisitionBannerViewModel::StopListening()
{
	AcquisitionListener.Unregister();
	if (UWorld* World = TimerWorld.Get())
	{
		World->GetTimerManager().ClearTimer(ExpiryTimer);
	}

	OwnerController.Reset();
	TimerWorld.Reset();
	Settings = nullptr;
	MajorQueue.Reset();
	MajorEntry = FTerAcquisitionBannerEntry();
	MinorExpiryTimes.Reset();
	MinorEntries.Reset();
}

void UTerAcquisitionBannerViewModel::BeginDestroy()
{
	StopListening();
	Super::BeginDestroy();
}

void UTerAcquisitionBannerViewModel::HandleAcquisition(FGameplayTag Channel, const FTerItemAcquiredMessage& Message)
{
	const APlayerController* Controller = OwnerController.Get();
	if (!Controller || !Message.PlayerState || Controller->PlayerState.Get() != Message.PlayerState.Get())
	{
		return;
	}

	TArray<FTerAcquisitionBannerEntry> Lines;
	for (const FTerItemGrant& Item : Message.Items)
	{
		if (!Item.Definition || Item.Quantity <= 0
			|| TerAcquisitionBannerViewModelPrivate::ResolveKind(*Item.Definition, *Settings) != Kind)
		{
			continue;
		}

		Lines.Add(TerAcquisitionBannerViewModelPrivate::MakeEntry(Controller, *Item.Definition, Item.Quantity));
	}

	if (Kind == ETerAcquisitionBannerKind::Minor && Message.Nux > 0)
	{
		FTerAcquisitionBannerEntry& Nux = Lines.AddDefaulted_GetRef();
		Nux.DisplayName = LOCTEXT("NuxName", "NUX");
		Nux.Quantity = Message.Nux;
	}

	if (Lines.IsEmpty())
	{
		return;
	}

	for (FTerAcquisitionBannerEntry& Line : Lines)
	{
		Line.Serial = ++NextSerial;
	}

	if (Kind == ETerAcquisitionBannerKind::Major)
	{
		MajorQueue.Append(MoveTemp(Lines));
		if (!MajorEntry.IsSet())
		{
			AdvanceMajor();
		}
	}
	else
	{
		AddMinorLines(MoveTemp(Lines));
	}
}

void UTerAcquisitionBannerViewModel::AdvanceMajor()
{
	UWorld* World = TimerWorld.Get();
	if (!World)
	{
		return;
	}

	if (MajorQueue.IsEmpty())
	{
		MajorEntry = FTerAcquisitionBannerEntry();
	}
	else
	{
		MajorEntry = MoveTemp(MajorQueue[0]);
		MajorQueue.RemoveAt(0, EAllowShrinking::No);

		const float Duration = FMath::Max(0.01f, Settings->MajorDisplaySeconds);
		World->GetTimerManager().SetTimer(ExpiryTimer, this, &ThisClass::AdvanceMajor, Duration, false);
	}

	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MajorEntry);
}

void UTerAcquisitionBannerViewModel::AddMinorLines(TArray<FTerAcquisitionBannerEntry>&& Lines)
{
	const UWorld* World = TimerWorld.Get();
	if (!World)
	{
		return;
	}

	const int32 IncomingCount = Lines.Num();
	const double Deadline = World->GetTimeSeconds() + FMath::Max(0.01f, Settings->MinorDisplaySeconds);
	MinorEntries.Append(MoveTemp(Lines));
	for (int32 Index = 0; Index < IncomingCount; ++Index)
	{
		MinorExpiryTimes.Add(Deadline);
	}

	const int32 Overflow = MinorEntries.Num() - FMath::Max(1, Settings->MaxMinorEntries);
	if (Overflow > 0)
	{
		MinorEntries.RemoveAt(0, Overflow, EAllowShrinking::No);
		MinorExpiryTimes.RemoveAt(0, Overflow, EAllowShrinking::No);
	}

	ScheduleMinorExpiry();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MinorEntries);
}

void UTerAcquisitionBannerViewModel::ExpireMinorLines()
{
	const UWorld* World = TimerWorld.Get();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	int32 ExpiredCount = 0;
	while (ExpiredCount < MinorExpiryTimes.Num() && MinorExpiryTimes[ExpiredCount] <= Now)
	{
		++ExpiredCount;
	}

	if (ExpiredCount > 0)
	{
		MinorEntries.RemoveAt(0, ExpiredCount, EAllowShrinking::No);
		MinorExpiryTimes.RemoveAt(0, ExpiredCount, EAllowShrinking::No);
	}

	ScheduleMinorExpiry();
	if (ExpiredCount > 0)
	{
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MinorEntries);
	}
}

void UTerAcquisitionBannerViewModel::ScheduleMinorExpiry()
{
	UWorld* World = TimerWorld.Get();
	if (!World || MinorExpiryTimes.IsEmpty())
	{
		return;
	}

	const float TimeLeft = static_cast<float>(MinorExpiryTimes[0] - World->GetTimeSeconds());
	const float Delay = FMath::Max(0.001f, TimeLeft);
	World->GetTimerManager().SetTimer(ExpiryTimer, this, &ThisClass::ExpireMinorLines, Delay, false);
}

#undef LOCTEXT_NAMESPACE
