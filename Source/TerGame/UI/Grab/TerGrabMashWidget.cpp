#include "UI/Grab/TerGrabMashWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

TSharedRef<SWidget> UTerGrabMashWidget::RebuildWidget()
{
	// Default layout when no widget blueprint supplies one: centred near the bottom of the screen.
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UOverlay* Screen = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Screen"));
		WidgetTree->RootWidget = Screen;
		Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
		if (UOverlaySlot* S = Screen->AddChildToOverlay(Root))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Bottom);
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 220.0f));
		}
		PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PromptText"));
		PromptText->SetText(FText::FromString(TEXT("E 연타!")));   // "E 연타!"
		FSlateFontInfo Font = PromptText->GetFont();
		Font.Size = 30;
		PromptText->SetFont(Font);
		PromptText->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(PromptText))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GaugeSize"));
		Size->SetWidthOverride(440.0f);
		Size->SetHeightOverride(22.0f);
		GaugeBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("GaugeBar"));
		GaugeBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.62f, 0.12f));
		GaugeBar->SetPercent(0.0f);
		Size->AddChild(GaugeBar);
		if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Size)) { S->SetHorizontalAlignment(HAlign_Center); }
	}
	return Super::RebuildWidget();
}

void UTerGrabMashWidget::SetGauge(float InGauge, float TimeLeft)
{
	if (GaugeBar) { GaugeBar->SetPercent(FMath::Clamp(InGauge, 0.0f, 1.0f)); }
}

void UTerGrabMashWidget::Pulse()
{
	PulseAlpha = 1.0f;
}

void UTerGrabMashWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (PulseAlpha <= 0.0f || !Root) { return; }
	PulseAlpha = FMath::Max(0.0f, PulseAlpha - InDeltaTime * 8.0f);
	Root->SetRenderScale(FVector2D(1.0f + 0.12f * PulseAlpha));
}
