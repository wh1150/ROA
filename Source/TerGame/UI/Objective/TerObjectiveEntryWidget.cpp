#include "UI/Objective/TerObjectiveEntryWidget.h"

#include "CommonTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Engine/World.h"
#include "UI/Objective/TerObjectiveSubEntryWidget.h"

void UTerObjectiveEntryWidget::SetObjective(const FTerObjectiveChangedMessage& Objective)
{
	if (Snapshot.RequestId != Objective.RequestId)
	{
		// DynamicEntryBox can reuse a removed entry from its widget pool.
		StopAllAnimations();
		SetRenderOpacity(1.f);
		bFadingOut = false;
	}
	Snapshot = Objective;
	if (TitleText)
	{
		TitleText->SetText(Snapshot.Title);
	}
	if (SubObjectiveEntries)
	{
		SubObjectiveEntries->Reset();
		for (const FTerObjectiveSubSnapshot& Sub : Snapshot.SubObjectives)
		{
			if (UTerObjectiveSubEntryWidget* Entry = SubObjectiveEntries->CreateEntry<UTerObjectiveSubEntryWidget>())
			{
				Entry->SetSubObjective(Sub);
			}
		}
	}
	OnCompletedStyleChanged(Snapshot.State == ETerObjectiveState::Completed);
	OnObjectiveUpdated(Snapshot);
	if (Snapshot.bFadingOut && !bFadingOut)
	{
		bFadingOut = true;
		const float Elapsed = FMath::Max(0.0, GetWorld()->GetTimeSeconds() - Snapshot.FadeStartedAt);
		const float RemainingHold = FMath::Max(0.f, Snapshot.CompletedHoldSeconds - Elapsed);
		const float RemainingFade = FMath::Max(0.f,
			Snapshot.FadeOutSeconds - FMath::Max(0.f, Elapsed - Snapshot.CompletedHoldSeconds));
		OnObjectiveFadeOutStarted(RemainingHold, RemainingFade);
	}
}
