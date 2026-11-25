#include "UI/Objective/TerObjectiveEntryWidget.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"
#include "Components/SizeBox.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Widgets/SWidget.h"

void UTerObjectiveEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// Pooled entries are initialized once and reused, so the finish callback is bound once here.
	if (ObjectiveDisappear)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &ThisClass::HandleDisappearFinished);
		BindToAnimationFinished(ObjectiveDisappear, Finished);
	}
}

void UTerObjectiveEntryWidget::NativeDestruct()
{
	StopReveal();
	PendingLeft.Unbind();
	bLeaving = false;
	Super::NativeDestruct();
}

void UTerObjectiveEntryWidget::PlayAppear()
{
	bLeaving = false;
	PendingLeft.Unbind();
	StartReveal(true);
	if (ObjectiveAppear)
	{
		PlayAnimation(ObjectiveAppear);
	}
}

bool UTerObjectiveEntryWidget::PlayLeave(FTerObjectiveEntryLeft OnLeft)
{
	if (!ObjectiveDisappear && !RevealBox)
	{
		return false;
	}

	bLeaving = true;
	PendingLeft = MoveTemp(OnLeft);
	if (ObjectiveDisappear)
	{
		PlayAnimation(ObjectiveDisappear);
	}
	else
	{
		StartReveal(false);
	}
	return true;
}

void UTerObjectiveEntryWidget::HandleDisappearFinished()
{
	if (bLeaving)
	{
		StartReveal(false);
	}
}

void UTerObjectiveEntryWidget::StartReveal(bool bOpen)
{
	StopReveal();
	bRevealOpening = bOpen;
	RevealElapsed = 0.0f;
	if (!RevealBox || RevealDuration <= 0.0f)
	{
		if (RevealBox)
		{
			RevealBox->ClearHeightOverride();
		}
		if (!bOpen)
		{
			FinishLeave();
		}
		return;
	}

	RevealBox->SetHeightOverride(bOpen ? 0.0f : RevealBox->GetDesiredSize().Y);
	// Layout height cannot be keyed in a widget animation, so it is stepped here only while opening or closing.
	RevealTimer = TakeWidget()->RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateUObject(this, &ThisClass::TickReveal));
}

EActiveTimerReturnType UTerObjectiveEntryWidget::TickReveal(double CurrentTime, float DeltaTime)
{
	if (!RevealBox)
	{
		RevealTimer.Reset();
		return EActiveTimerReturnType::Stop;
	}

	RevealElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(RevealElapsed / RevealDuration, 0.0f, 1.0f);
	const UWidget* Content = RevealBox->GetContent();
	const float FullHeight = Content ? Content->GetDesiredSize().Y : 0.0f;
	const float Eased = FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 2.0f);
	RevealBox->SetHeightOverride(FullHeight * (bRevealOpening ? Eased : 1.0f - Eased));
	if (Alpha < 1.0f)
	{
		return EActiveTimerReturnType::Continue;
	}

	RevealTimer.Reset();
	if (bRevealOpening)
	{
		// Fully open: follow the content again (later title or count changes resize naturally).
		RevealBox->ClearHeightOverride();
	}
	else
	{
		FinishLeave();
	}
	return EActiveTimerReturnType::Stop;
}

void UTerObjectiveEntryWidget::FinishLeave()
{
	// The owner removes this entry (back to the pool) in the callback, so it runs on the next tick,
	// outside the animation or Slate timer that is finishing now.
	UWorld* World = GetWorld();
	if (!World)
	{
		FTerObjectiveEntryLeft Left = MoveTemp(PendingLeft);
		PendingLeft.Unbind();
		Left.ExecuteIfBound(this);
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!bLeaving)
		{
			return;
		}
		bLeaving = false;
		FTerObjectiveEntryLeft Left = MoveTemp(PendingLeft);
		PendingLeft.Unbind();
		Left.ExecuteIfBound(this);
	}));
}

void UTerObjectiveEntryWidget::StopReveal()
{
	if (const TSharedPtr<FActiveTimerHandle> Timer = RevealTimer)
	{
		RevealTimer.Reset();
		if (const TSharedPtr<SWidget> Slate = GetCachedWidget())
		{
			Slate->UnRegisterActiveTimer(Timer.ToSharedRef());
		}
	}
}

void UTerObjectiveEntryWidget::SetEntry(const FTerObjectiveViewEntry& Entry, UTerObjectiveViewModel* ViewModel)
{
	const bool bWasCompleted = ObjectiveId == Entry.ObjectiveId && bCompleted;
	ObjectiveId = Entry.ObjectiveId;
	ObjectiveViewModel = ViewModel;
	bCompleted = Entry.bCompleted;
	const bool bBecameCompleted = bCompleted && !bWasCompleted;
	if (TitleText)
	{
		TitleText->SetText(Entry.Title);
	}
	if (DescriptionText)
	{
		if (Entry.Description.IsEmpty())
		{
			DescriptionText->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			DescriptionText->SetText(Entry.Description);
			DescriptionText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	if (CountText)
	{
		CountText->SetVisibility(Entry.bShowCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		CountText->SetText(FText::Format(NSLOCTEXT("TerObjective", "Count", "{0}/{1}"),
			FText::AsNumber(Entry.Count), FText::AsNumber(Entry.RequiredCount)));
	}
	OnEntryUpdated(Entry);
	if (bBecameCompleted)
	{
		OnEntryCompleted();
	}
}

void UTerObjectiveEntryWidget::NotifyCompletionPresented()
{
	if (bCompleted)
	{
		if (UTerObjectiveViewModel* ViewModel = ObjectiveViewModel.Get())
		{
			ViewModel->ReleaseCompleted(ObjectiveId);
		}
	}
}

void UTerObjectiveEntryWidget::OnEntryCompleted_Implementation()
{
	NotifyCompletionPresented();
}
