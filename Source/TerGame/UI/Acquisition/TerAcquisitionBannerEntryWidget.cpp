#include "UI/Acquisition/TerAcquisitionBannerEntryWidget.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"
#include "Components/SizeBox.h"
#include "MVVMSubsystem.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "View/MVVMView.h"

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

void UTerAcquisitionBannerEntryWidget::NativeDestruct()
{
	PendingLeft.Unbind();
	Super::NativeDestruct();
}

void UTerAcquisitionBannerEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!PendingLeft.IsBound() || !EntryDisappear || !IsAnimationPlaying(EntryDisappear))
	{
		return;
	}

	const float Duration = EntryDisappear->GetEndTime() - EntryDisappear->GetStartTime();
	const float Progress = FMath::Clamp(GetAnimationCurrentTime(EntryDisappear) / Duration, 0.0f, 1.0f);
	if (EntryHeightBox && LeavingHeight > 0.0f)
	{
		// 행의 실제 높이를 줄여 아래 항목이 퇴장 중에도 자리를 채우게 한다.
		const float Height = FMath::Lerp(LeavingHeight, 0.0f, FMath::SmoothStep(0.0f, 1.0f, Progress));
		if (Height != EntryHeightBox->GetHeightOverride())
		{
			EntryHeightBox->SetHeightOverride(Height);
		}
	}
	OnEntryDisappearProgress(Progress);
}

void UTerAcquisitionBannerEntryWidget::SetEntry(const FTerAcquisitionBannerEntry& Entry, bool bAppear)
{
	PendingLeft.Unbind();
	if (EntryDisappear && IsAnimationPlaying(EntryDisappear))
	{
		StopAnimation(EntryDisappear);
	}
	if (EntryHeightBox && LeavingHeight > 0.0f)
	{
		EntryHeightBox->ClearHeightOverride();
	}
	LeavingHeight = 0.0f;

	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
	{
		if (!EntryViewModel)
		{
			EntryViewModel = NewObject<UTerItemEntryViewModel>(this);
		}
		const bool bNameChanged = !EntryViewModel->DisplayName.EqualTo(Entry.DisplayName);
		const bool bQuantityChanged = EntryViewModel->Quantity != Entry.Quantity;
		EntryViewModel->DisplayName = Entry.DisplayName;
		EntryViewModel->Quantity = Entry.Quantity;

		TScriptInterface<INotifyFieldValueChanged> Source;
		Source.SetObject(EntryViewModel.Get());
		Source.SetInterface(EntryViewModel.Get());
		static const FName SourceName(TEXT("AcquiredItem"));
		if (View->GetViewModel(SourceName).GetObject() != EntryViewModel.Get())
		{
			View->SetViewModel(SourceName, Source);
		}
		else
		{
			using FFields = UTerItemEntryViewModel::FFieldNotificationClassDescriptor;
			if (bNameChanged)
			{
				EntryViewModel->BroadcastFieldValueChanged(FFields::DisplayName);
			}
			if (bQuantityChanged)
			{
				EntryViewModel->BroadcastFieldValueChanged(FFields::Quantity);
			}
		}
	}

	const ESlateVisibility QuantityVisibility = Entry.Quantity > 1
		? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (MultiplyText)
	{
		MultiplyText->SetVisibility(QuantityVisibility);
	}
	if (QuantityText)
	{
		QuantityText->SetVisibility(QuantityVisibility);
	}
	OnEntryUpdated(Entry);

	if (bAppear && EntryAppear)
	{
		PlayAnimation(EntryAppear);
	}
}

bool UTerAcquisitionBannerEntryWidget::PlayDisappear(FTerAcquisitionBannerEntryLeft OnLeft)
{
	if (!EntryDisappear || EntryDisappear->GetEndTime() <= EntryDisappear->GetStartTime())
	{
		return false;
	}

	if (EntryAppear && IsAnimationPlaying(EntryAppear))
	{
		StopAnimation(EntryAppear);
	}
	PendingLeft = MoveTemp(OnLeft);
	OnEntryLeaving();
	if (EntryHeightBox)
	{
		ForceLayoutPrepass();
		LeavingHeight = static_cast<float>(EntryHeightBox->GetDesiredSize().Y);
		if (LeavingHeight > 0.0f)
		{
			EntryHeightBox->SetHeightOverride(LeavingHeight);
		}
	}
	PlayAnimation(EntryDisappear, 0.0f, 1, EUMGSequencePlayMode::Forward, 1.0f, true);
	return true;
}

void UTerAcquisitionBannerEntryWidget::HandleDisappearFinished()
{
	// Copy first: the owner removes this entry (back to the pool) inside the callback.
	FTerAcquisitionBannerEntryLeft Left = MoveTemp(PendingLeft);
	PendingLeft.Unbind();
	Left.ExecuteIfBound(this);
}
