#include "UI/Objective/TerObjectiveSubEntryWidget.h"

#include "CommonTextBlock.h"

void UTerObjectiveSubEntryWidget::SetSubObjective(const FTerObjectiveSubSnapshot& SubObjective)
{
	Snapshot = SubObjective;
	if (TitleText)
	{
		TitleText->SetText(Snapshot.Text);
	}
	if (CountText)
	{
		CountText->SetVisibility(Snapshot.TargetCount > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		CountText->SetText(FText::Format(NSLOCTEXT("Ter.Objective", "Count", "{0} / {1}"),
			FText::AsNumber(Snapshot.CurrentCount), FText::AsNumber(Snapshot.TargetCount)));
	}
	OnSatisfiedStyleChanged(Snapshot.bSatisfied);
}
