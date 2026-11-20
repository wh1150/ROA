#include "UI/Objective/TerObjectiveEntryWidget.h"

#include "CommonTextBlock.h"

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
