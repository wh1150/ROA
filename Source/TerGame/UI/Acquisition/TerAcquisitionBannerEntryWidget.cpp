#include "UI/Acquisition/TerAcquisitionBannerEntryWidget.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"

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

void UTerAcquisitionBannerEntryWidget::SetEntry(const FTerAcquisitionBannerEntry& Entry, bool bAppear)
{
	PendingLeft.Unbind();

	if (NameText)
	{
		NameText->SetText(Entry.DisplayName);
	}

	if (QuantityText)
	{
		QuantityText->SetText(FText::Format(LOCTEXT("EntryQuantity", "×{0}"), FText::AsNumber(Entry.Quantity)));
		QuantityText->SetVisibility(Entry.Quantity > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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
