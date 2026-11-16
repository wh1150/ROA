#include "UI/Objective/TerObjectivePanelWidget.h"

#include "Components/DynamicEntryBox.h"
#include "UI/Objective/TerObjectiveEntryWidget.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerObjectivePanelWidget)

void UTerObjectivePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// TerInteractionWidget과 같이 위젯 수명 동안 ViewModel을 직접 소유한다.
	ObjectiveViewModel = NewObject<UTerObjectiveViewModel>(this);
	ObjectiveViewModel->AddFieldValueChangedDelegate(
		UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Objectives,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleObjectivesChanged));

	// StartListening은 현재 진행도 전체를 요청하므로 늦게 생성된 패널도 진행 중인 목표를 복원한다.
	bFadingOut = false;
	ObjectiveViewModel->StartListening(GetOwningPlayer());
	RefreshObjectives();
}

void UTerObjectivePanelWidget::NativeDestruct()
{
	if (ObjectiveViewModel)
	{
		ObjectiveViewModel->RemoveAllFieldValueChangedDelegates(this);
		ObjectiveViewModel->StopListening();
		ObjectiveViewModel = nullptr;
	}

	if (ObjectiveEntries)
	{
		ObjectiveEntries->Reset();
	}

	Super::NativeDestruct();
}

void UTerObjectivePanelWidget::HandleObjectivesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	RefreshObjectives();
}

void UTerObjectivePanelWidget::RefreshObjectives()
{
	const bool bHasObjectives = ObjectiveViewModel && !ObjectiveViewModel->Objectives.IsEmpty();
	SetVisibility(bHasObjectives ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	bool bAllFading = bHasObjectives;
	float HoldSeconds = 0.f;
	float FadeSeconds = 0.f;
	if (bHasObjectives)
	{
		for (const FTerObjectiveChangedMessage& Objective : ObjectiveViewModel->Objectives)
		{
			bAllFading &= Objective.bFadingOut;
			HoldSeconds = FMath::Max(HoldSeconds, Objective.CompletedHoldSeconds);
			FadeSeconds = FMath::Max(FadeSeconds, Objective.FadeOutSeconds);
		}
	}
	if (bAllFading != bFadingOut)
	{
		bFadingOut = bAllFading;
		if (bAllFading)
		{
			OnObjectivesFadeOutStarted(HoldSeconds, FadeSeconds);
		}
		else
		{
			OnObjectivesFadeOutReset();
		}
	}

	if (!ObjectiveEntries)
	{
		return;
	}

	// 진행도는 몇 개뿐이고 횟수가 바뀔 때만 갱신되므로 매번 다시 만든다.
	ObjectiveEntries->Reset();
	if (!bHasObjectives)
	{
		return;
	}

	for (const FTerObjectiveChangedMessage& Objective : ObjectiveViewModel->Objectives)
	{
		if (UTerObjectiveEntryWidget* Entry = ObjectiveEntries->CreateEntry<UTerObjectiveEntryWidget>())
		{
			Entry->SetObjective(Objective);
		}
	}
}
