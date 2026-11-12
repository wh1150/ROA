#include "UI/Objective/TerObjectiveEntryWidget.h"

#include "CommonTextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerObjectiveEntryWidget)

#define LOCTEXT_NAMESPACE "Ter.ObjectiveEntry"

void UTerObjectiveEntryWidget::SetObjective(const FTerObjectiveChangedMessage& Objective)
{
	if (TitleText)
	{
		TitleText->SetText(Objective.Title);
	}

	if (!CountText)
	{
		return;
	}

	if (Objective.bCompleted)
	{
		CountText->SetText(LOCTEXT("Completed", "완료"));
		if (CompletedCountStyle)
		{
			CountText->SetStyle(CompletedCountStyle);
		}
	}
	else
	{
		CountText->SetText(FText::Format(
			LOCTEXT("Count", "{0} / {1}"),
			FText::AsNumber(Objective.CurrentCount),
			FText::AsNumber(Objective.TargetCount)));
		if (InProgressCountStyle)
		{
			CountText->SetStyle(InProgressCountStyle);
		}
	}
}

#undef LOCTEXT_NAMESPACE
