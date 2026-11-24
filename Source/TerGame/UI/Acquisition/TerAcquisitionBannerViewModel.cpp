#include "UI/Acquisition/TerAcquisitionBannerViewModel.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_UI.h"
#include "Items/TerItemDefinition.h"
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
	MajorText = FText::GetEmpty();
	MinorExpiryTimes.Reset();
	MinorTexts.Reset();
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

	TArray<FText> Lines;
	for (const FTerItemGrant& Item : Message.Items)
	{
		if (!Item.Definition || Item.Quantity <= 0
			|| TerAcquisitionBannerViewModelPrivate::ResolveKind(*Item.Definition, *Settings) != Kind)
		{
			continue;
		}

		Lines.Add(FText::Format(
			LOCTEXT("ItemQuantity", "{0} ×{1}"),
			Item.Definition->GetDisplayName(),
			FText::AsNumber(Item.Quantity)));
	}

	if (Kind == ETerAcquisitionBannerKind::Minor && Message.Nux > 0)
	{
		Lines.Add(FText::Format(LOCTEXT("NuxQuantity", "+{0} NUX"), FText::AsNumber(Message.Nux)));
	}

	if (Lines.IsEmpty())
	{
		return;
	}

	if (Kind == ETerAcquisitionBannerKind::Major)
	{
		MajorQueue.Append(MoveTemp(Lines));
		if (MajorText.IsEmpty())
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
		MajorText = FText::GetEmpty();
	}
	else
	{
		MajorText = MoveTemp(MajorQueue[0]);
		MajorQueue.RemoveAt(0, EAllowShrinking::No);

		const float Duration = FMath::Max(0.01f, Settings->MajorDisplaySeconds);
		World->GetTimerManager().SetTimer(ExpiryTimer, this, &ThisClass::AdvanceMajor, Duration, false);
	}

	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MajorText);
}

void UTerAcquisitionBannerViewModel::AddMinorLines(TArray<FText>&& Lines)
{
	const UWorld* World = TimerWorld.Get();
	if (!World)
	{
		return;
	}

	const int32 IncomingCount = Lines.Num();
	const double Deadline = World->GetTimeSeconds() + FMath::Max(0.01f, Settings->MinorDisplaySeconds);
	MinorTexts.Append(MoveTemp(Lines));
	for (int32 Index = 0; Index < IncomingCount; ++Index)
	{
		MinorExpiryTimes.Add(Deadline);
	}

	const int32 Overflow = MinorTexts.Num() - FMath::Max(1, Settings->MaxMinorEntries);
	if (Overflow > 0)
	{
		MinorTexts.RemoveAt(0, Overflow, EAllowShrinking::No);
		MinorExpiryTimes.RemoveAt(0, Overflow, EAllowShrinking::No);
	}

	ScheduleMinorExpiry();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MinorTexts);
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
		MinorTexts.RemoveAt(0, ExpiredCount, EAllowShrinking::No);
		MinorExpiryTimes.RemoveAt(0, ExpiredCount, EAllowShrinking::No);
	}

	ScheduleMinorExpiry();
	if (ExpiredCount > 0)
	{
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MinorTexts);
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
