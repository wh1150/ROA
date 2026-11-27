#include "UI/Acquisition/TerAcquisitionBannerWidget.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "UI/Acquisition/TerAcquisitionBannerEntryWidget.h"
#include "UI/Acquisition/TerAcquisitionBannerSettings.h"
#include "UI/Acquisition/TerAcquisitionBannerViewModel.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerWidget)

#define LOCTEXT_NAMESPACE "TerAcquisitionBanner"

namespace TerAcquisitionBannerWidgetPrivate
{
	FText FormatQuantity(int32 Quantity)
	{
		return FText::Format(LOCTEXT("Quantity", "×{0}"), FText::AsNumber(Quantity));
	}
}

void UTerAcquisitionBannerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);

	const bool bIsMajor = BannerKind == ETerAcquisitionBannerKind::Major;
	const bool bHasRequiredWidget = bIsMajor ? IsValid(MajorLabel.Get()) : IsValid(MinorEntryBox.Get());
	if (!ensureMsgf(BannerSettings && bHasRequiredWidget,
		TEXT("%s requires BannerSettings and the binding for its banner kind."), *GetName()))
	{
		return;
	}

	BannerViewModel = NewObject<UTerAcquisitionBannerViewModel>(this);
	using FBanners = UTerAcquisitionBannerViewModel::FFieldNotificationClassDescriptor;
	BannerViewModel->AddFieldValueChangedDelegate(
		bIsMajor ? FBanners::MajorEntry : FBanners::MinorEntries,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleBannerChanged));
	BannerViewModel->StartListening(GetOwningPlayer(), *BannerSettings, BannerKind);
	RefreshBanner();
}

void UTerAcquisitionBannerWidget::NativeDestruct()
{
	if (BannerViewModel)
	{
		BannerViewModel->RemoveAllFieldValueChangedDelegates(this);
		BannerViewModel->StopListening();
		BannerViewModel = nullptr;
	}

	if (MajorDisappear && bMajorFinishBound)
	{
		UnbindAllFromAnimationFinished(MajorDisappear);
	}
	bMajorFinishBound = false;
	LastMinorSerial = 0;
	if (MinorEntryBox)
	{
		MinorEntryBox->Reset();
	}
	MinorWidgets.Reset();
	MinorSerials.Reset();
	LeavingMinorWidgets.Reset();
	ShownMajorSerial = 0;
	bMajorLeaving = false;

	Super::NativeDestruct();
}

void UTerAcquisitionBannerWidget::HandleBannerChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	RefreshBanner();
}

void UTerAcquisitionBannerWidget::RefreshBanner()
{
	if (BannerKind == ETerAcquisitionBannerKind::Major)
	{
		RefreshMajor();
	}
	else
	{
		RefreshMinorEntries();
	}

	UpdateBannerVisibility();
}

void UTerAcquisitionBannerWidget::UpdateBannerVisibility()
{
	// Stays visible while a disappear animation is still playing.
	const bool bHasContent = BannerKind == ETerAcquisitionBannerKind::Major
		? ShownMajorSerial != 0 || bMajorLeaving
		: !MinorWidgets.IsEmpty() || !LeavingMinorWidgets.IsEmpty();
	SetVisibility(bHasContent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerAcquisitionBannerWidget::RefreshMajor()
{
	if (bMajorLeaving)
	{
		// The latest VM entry is applied when the disappear animation ends.
		return;
	}

	const FTerAcquisitionBannerEntry& Entry = BannerViewModel->MajorEntry;
	if (ShownMajorSerial != 0 && Entry.Serial != ShownMajorSerial && MajorDisappear)
	{
		if (!bMajorFinishBound)
		{
			FWidgetAnimationDynamicEvent Finished;
			Finished.BindDynamic(this, &ThisClass::HandleMajorDisappearFinished);
			BindToAnimationFinished(MajorDisappear, Finished);
			bMajorFinishBound = true;
		}
		bMajorLeaving = true;
		PlayAnimation(MajorDisappear);
		return;
	}

	ShowMajor(Entry);
}

void UTerAcquisitionBannerWidget::HandleMajorDisappearFinished()
{
	if (!bMajorLeaving)
	{
		return;
	}

	bMajorLeaving = false;
	ShownMajorSerial = 0;
	if (BannerViewModel)
	{
		ShowMajor(BannerViewModel->MajorEntry);
	}
	UpdateBannerVisibility();
}

void UTerAcquisitionBannerWidget::ShowMajor(const FTerAcquisitionBannerEntry& Entry)
{
	if (!Entry.IsSet())
	{
		ShownMajorSerial = 0;
		return;
	}
	if (Entry.Serial == ShownMajorSerial)
	{
		return;
	}

	ShownMajorSerial = Entry.Serial;

	if (BackgroundImage)
	{
		BackgroundImage->SetBrushTintColor(FLinearColor(
			Entry.GradeColor.R, Entry.GradeColor.G, Entry.GradeColor.B, 1.0f));
	}

	MajorLabel->SetText(Entry.Quantity > 1
		? FText::Format(LOCTEXT("MajorNameQuantity", "{0} {1}"), Entry.DisplayName,
			TerAcquisitionBannerWidgetPrivate::FormatQuantity(Entry.Quantity))
		: Entry.DisplayName);

	if (MajorDescription)
	{
		MajorDescription->SetText(Entry.Description);
		MajorDescription->SetVisibility(Entry.Description.IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (MajorIcon)
	{
		if (Entry.Icon.IsNull())
		{
			MajorIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			// Streams the texture in asynchronously; the WBP owns the image size.
			MajorIcon->SetBrushFromSoftTexture(Entry.Icon, false);
			MajorIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}

	if (MajorAppear)
	{
		PlayAnimation(MajorAppear);
	}
}

void UTerAcquisitionBannerWidget::RefreshMinorEntries()
{
	// Lines leave from the front (expiry, overflow) and arrive at the back. Only the changed lines are touched so a line
	// already on screen does not replay its appear animation; a leaving line plays its disappear animation first.
	const TArray<FTerAcquisitionBannerEntry>& Lines = BannerViewModel->MinorEntries;
	for (int32 Index = MinorWidgets.Num() - 1; Index >= 0; --Index)
	{
		const int32 Serial = MinorSerials[Index];
		if (Lines.ContainsByPredicate([Serial](const FTerAcquisitionBannerEntry& Line) { return Line.Serial == Serial; }))
		{
			continue;
		}

		UTerAcquisitionBannerEntryWidget* Widget = MinorWidgets[Index];
		MinorWidgets.RemoveAt(Index);
		MinorSerials.RemoveAt(Index);
		if (!Widget)
		{
			continue;
		}
		if (Widget->PlayDisappear(FTerAcquisitionBannerEntryLeft::CreateUObject(this, &ThisClass::HandleMinorEntryLeft)))
		{
			LeavingMinorWidgets.Add(Widget);
		}
		else
		{
			MinorEntryBox->RemoveEntry(Widget);
		}
	}

	for (const FTerAcquisitionBannerEntry& Line : Lines)
	{
		if (Line.Serial <= LastMinorSerial)
		{
			continue;
		}
		LastMinorSerial = Line.Serial;
		if (UTerAcquisitionBannerEntryWidget* Widget = MinorEntryBox->CreateEntry<UTerAcquisitionBannerEntryWidget>())
		{
			Widget->SetEntry(Line, true);
			MinorWidgets.Add(Widget);
			MinorSerials.Add(Line.Serial);
		}
	}
}

void UTerAcquisitionBannerWidget::HandleMinorEntryLeft(UTerAcquisitionBannerEntryWidget* Widget)
{
	if (LeavingMinorWidgets.Remove(Widget) == 0)
	{
		return;
	}

	if (MinorEntryBox)
	{
		MinorEntryBox->RemoveEntry(Widget);
	}
	UpdateBannerVisibility();
}

#undef LOCTEXT_NAMESPACE
