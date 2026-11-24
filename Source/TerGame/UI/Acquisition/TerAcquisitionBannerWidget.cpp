#include "UI/Acquisition/TerAcquisitionBannerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/VerticalBox.h"
#include "UI/Acquisition/TerAcquisitionBannerSettings.h"
#include "UI/Acquisition/TerAcquisitionBannerViewModel.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerWidget)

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
		bIsMajor ? FBanners::MajorText : FBanners::MinorTexts,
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
		MajorLabel->SetText(BannerViewModel->MajorText);
		bHasEntries = !BannerViewModel->MajorText.IsEmpty();
	}
	else
	{
		RefreshMinorRows();
		bHasEntries = !BannerViewModel->MinorTexts.IsEmpty();
	}

	SetVisibility(bHasEntries ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerAcquisitionBannerWidget::RefreshMinorRows()
{
	const TArray<FText>& Lines = BannerViewModel->MinorTexts;
	while (MinorRows.Num() < Lines.Num())
	{
		UCommonTextBlock* Row = WidgetTree->ConstructWidget<UCommonTextBlock>();
		if (MinorTextStyle)
		{
			Row->SetStyle(MinorTextStyle);
		}

		MinorEntries->AddChildToVerticalBox(Row);
		MinorRows.Add(Row);
	}

	for (int32 Index = 0; Index < MinorRows.Num(); ++Index)
	{
		UCommonTextBlock* Row = MinorRows[Index];
		if (Lines.IsValidIndex(Index))
		{
			Row->SetText(Lines[Index]);
			Row->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Row->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}
