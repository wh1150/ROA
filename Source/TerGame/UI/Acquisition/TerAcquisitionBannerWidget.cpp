#include "UI/Acquisition/TerAcquisitionBannerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/VerticalBox.h"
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
	const bool bHasRequiredWidget = bIsMajor ? IsValid(MajorLabel.Get()) : IsValid(MinorEntries.Get());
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

	Super::NativeDestruct();
}

void UTerAcquisitionBannerWidget::HandleBannerChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	RefreshBanner();
}

void UTerAcquisitionBannerWidget::RefreshBanner()
{
	bool bHasEntries = false;
	if (BannerKind == ETerAcquisitionBannerKind::Major)
	{
		RefreshMajor(BannerViewModel->MajorEntry);
		bHasEntries = BannerViewModel->MajorEntry.IsSet();
	}
	else
	{
		RefreshMinorRows();
		bHasEntries = !BannerViewModel->MinorEntries.IsEmpty();
	}

	SetVisibility(bHasEntries ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerAcquisitionBannerWidget::RefreshMajor(const FTerAcquisitionBannerEntry& Entry)
{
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
}

void UTerAcquisitionBannerWidget::RefreshMinorRows()
{
	const TArray<FTerAcquisitionBannerEntry>& Lines = BannerViewModel->MinorEntries;
	while (MinorRows.Num() < Lines.Num())
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		UCommonTextBlock* Name = WidgetTree->ConstructWidget<UCommonTextBlock>();
		UCommonTextBlock* Quantity = WidgetTree->ConstructWidget<UCommonTextBlock>();
		if (MinorTextStyle)
		{
			Name->SetStyle(MinorTextStyle);
		}
		if (MinorQuantityStyle || MinorTextStyle)
		{
			Quantity->SetStyle(MinorQuantityStyle ? MinorQuantityStyle : MinorTextStyle);
		}

		Row->AddChildToHorizontalBox(Name)->SetVerticalAlignment(VAlign_Bottom);
		UHorizontalBoxSlot* QuantitySlot = Row->AddChildToHorizontalBox(Quantity);
		QuantitySlot->SetVerticalAlignment(VAlign_Bottom);
		QuantitySlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
		MinorEntries->AddChildToVerticalBox(Row);
		MinorRows.Add(Row);
		MinorNames.Add(Name);
		MinorQuantities.Add(Quantity);
	}

	for (int32 Index = 0; Index < MinorRows.Num(); ++Index)
	{
		if (Lines.IsValidIndex(Index))
		{
			MinorNames[Index]->SetText(FText::Format(LOCTEXT("MinorName", "+ {0}"), Lines[Index].DisplayName));
			MinorQuantities[Index]->SetText(TerAcquisitionBannerWidgetPrivate::FormatQuantity(Lines[Index].Quantity));
			MinorRows[Index]->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			MinorRows[Index]->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

#undef LOCTEXT_NAMESPACE
