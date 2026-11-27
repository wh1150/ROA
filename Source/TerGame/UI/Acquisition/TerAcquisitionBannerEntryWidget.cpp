#include "UI/Acquisition/TerAcquisitionBannerEntryWidget.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerEntryWidget)

#define LOCTEXT_NAMESPACE "TerAcquisitionBanner"

void UTerAcquisitionBannerEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// Pooled entries are initialized once and reused, so the finish callback is bound once here.
	if (EntryDisappear)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &ThisClass::HandleDisappearFinished);
		BindToAnimationFinished(EntryDisappear, Finished);
	}
}

void UTerAcquisitionBannerEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!NameText || !QuantityText || !FSlateApplication::IsInitialized())
	{
		return;
	}

	if (UHorizontalBoxSlot* QuantitySlot = Cast<UHorizontalBoxSlot>(QuantityText->Slot))
	{
		const TSharedRef<FSlateFontMeasure> FontMeasure =
			FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		FMargin QuantityPadding = QuantitySlot->GetPadding();
		QuantityPadding.Bottom = FontMeasure->GetBaseline(QuantityText->GetFont())
			- FontMeasure->GetBaseline(NameText->GetFont());
		QuantitySlot->SetPadding(QuantityPadding);
	}
}

void UTerAcquisitionBannerEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// DisableNativeTick keeps idle rows from ticking. UMG ticks the row while its animation plays.
	if (EntryHeightBox && PendingLeft.IsBound())
	{
		const float Duration = EntryDisappear->GetEndTime() - EntryDisappear->GetStartTime();
		if (Duration > 0.0f)
		{
			const float Alpha = FMath::Clamp(GetAnimationCurrentTime(EntryDisappear) / Duration, 0.0f, 1.0f);
			EntryHeightBox->SetHeightOverride(FMath::InterpEaseInOut(LeavingHeight, 0.0f, Alpha, 2.0f));
		}
	}
}

void UTerAcquisitionBannerEntryWidget::SetEntry(const FTerAcquisitionBannerEntry& Entry, bool bAppear)
{
	PendingLeft.Unbind();
	if (EntryHeightBox)
	{
		EntryHeightBox->ClearHeightOverride();
		EntryHeightBox->SetClipping(EWidgetClipping::Inherit);
	}

	if (NameText)
	{
		NameText->SetText(Entry.DisplayName);
	}

	if (QuantityText)
	{
		QuantityText->SetText(FText::Format(LOCTEXT("EntryQuantity", "×{0}"), FText::AsNumber(Entry.Quantity)));
		QuantityText->SetVisibility(Entry.Quantity > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (GradeUnderline)
	{
		GradeUnderline->SetColorAndOpacity(Entry.GradeColor);
	}

	OnEntryUpdated(Entry);

	if (bAppear && EntryAppear)
	{
		PlayAnimation(EntryAppear);
	}
}

bool UTerAcquisitionBannerEntryWidget::PlayDisappear(FTerAcquisitionBannerEntryLeft OnLeft)
{
	if (!EntryDisappear)
	{
		return false;
	}

	if (EntryHeightBox)
	{
		const FVector2D LocalSize = EntryHeightBox->GetCachedGeometry().GetLocalSize();
		LeavingHeight = LocalSize.Y;
		if (LeavingHeight <= 0.0f)
		{
			ForceLayoutPrepass();
			LeavingHeight = EntryHeightBox->GetDesiredSize().Y;
		}
		EntryHeightBox->SetClipping(EWidgetClipping::ClipToBounds);
	}

	PendingLeft = MoveTemp(OnLeft);
	PlayAnimation(EntryDisappear);
	return true;
}

void UTerAcquisitionBannerEntryWidget::HandleDisappearFinished()
{
	// Copy first: the owner removes this entry (back to the pool) inside the callback.
	FTerAcquisitionBannerEntryLeft Left = MoveTemp(PendingLeft);
	PendingLeft.Unbind();
	Left.ExecuteIfBound(this);
}

#undef LOCTEXT_NAMESPACE
