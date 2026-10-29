#include "UI/Death/TerRebootWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

UTerRebootWidget::UTerRebootWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);
}

void UTerRebootWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	LeftRows.Reset();
	RightRows.Reset();
	if (!WidgetTree) return;
	const auto Populate = [this](UVerticalBox* Box, const TArray<FText>& Lines,
		TArray<TObjectPtr<UCommonTextBlock>>& Rows, bool bBottomUp)
	{
		if (!Box) return;
		Box->ClearChildren();
		Rows.SetNum(Lines.Num());
		for (int32 SlotIndex = 0; SlotIndex < Lines.Num(); ++SlotIndex)
		{
			const int32 Index = bBottomUp ? Lines.Num() - SlotIndex - 1 : SlotIndex;
			UCommonTextBlock* Row = WidgetTree->ConstructWidget<UCommonTextBlock>();
			if (LogTextStyle) Row->SetStyle(LogTextStyle);
			Row->SetText(Lines[Index]);
			Row->SetColorAndOpacity(LogColor);
			Row->SetJustification(ETextJustify::Left);
			Row->SetVisibility(ESlateVisibility::HitTestInvisible);
			Row->SetRenderOpacity(IsDesignTime() ? 1.0f : 0.0f);
			Box->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 2.0f));
			Rows[Index] = Row;
		}
	};
	Populate(LeftRebootLog, LeftLines, LeftRows, false);
	Populate(RightRebootLog, RightLines, RightRows, true);
}

void UTerRebootWidget::SetRebootProgress(float Progress)
{
	Progress = FMath::Clamp(Progress, 0.0f, 1.0f);
	const float Fade = FMath::Clamp((1.0f - Progress) * 5.0f, 0.0f, 1.0f);
	const auto Update = [Progress, Fade](const TArray<TObjectPtr<UCommonTextBlock>>& Rows)
	{
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			if (Rows[Index])
			{
				const float Appearance = FMath::Clamp((Progress - static_cast<float>(Index) / (Rows.Num() + 1)) * 12.0f, 0.0f, 1.0f);
				Rows[Index]->SetRenderOpacity(Appearance * Fade);
			}
		}
	};
	Update(LeftRows);
	Update(RightRows);
}
