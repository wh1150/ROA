#include "UI/Acquisition/TerAcquisitionBannerEntryWidget.h"

#include "Animation/WidgetAnimation.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerEntryWidget)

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

void UTerAcquisitionBannerEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// DisableNativeTick keeps idle rows from ticking. UMG ticks the row while its animation plays.
	if (!PendingLeft.IsBound() || !EntryDisappear)
	{
		return;
	}

	const float Duration = EntryDisappear->GetEndTime() - EntryDisappear->GetStartTime();
	if (Duration > 0.0f)
	{
		const float Progress = FMath::Clamp(GetAnimationCurrentTime(EntryDisappear) / Duration, 0.0f, 1.0f);
		OnEntryDisappearProgress(Progress);
	}
}

void UTerAcquisitionBannerEntryWidget::SetEntry(const FTerAcquisitionBannerEntry& Entry, bool bAppear)
{
	PendingLeft.Unbind();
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
	OnEntryLeaving();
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
