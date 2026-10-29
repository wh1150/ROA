#include "UI/Death/TerRebootWidget.h"

#include "Blueprint/WidgetTree.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Player/TerPlayerController.h"
#include "Components/Image.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CommonTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

UTerRebootWidget::UTerRebootWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);
}

void UTerRebootWidget::NativeConstruct()
{
	Super::NativeConstruct();
	EndTransition();
	if (ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		Controller->RegisterRebootWidget(this);
	}
}

void UTerRebootWidget::NativeDestruct()
{
	if (ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		Controller->UnregisterRebootWidget(this);
	}
	EndTransition();
	Super::NativeDestruct();
}

bool UTerRebootWidget::BeginTransition(bool bToBlack, const UTerDeathScreenWidget* Style)
{
	UMaterialInterface* Material = Style ? (bToBlack ? Style->TVOffMaterial.Get() : Style->RebootMaterial.Get()) : nullptr;
	if (!TransitionImage || !Material || Material->GetMaterial()->MaterialDomain != MD_UI) return false;
	bCovering = bToBlack;
	TransitionImage->SetBrushFromMaterial(Material);
	TransitionMID = TransitionImage->GetDynamicMaterial();
	if (!TransitionMID) return false;
	TransitionMID->SetVectorParameterValue(TEXT("FadeColor"), Style->TransitionColor);
	TransitionMID->SetScalarParameterValue(TEXT("TileOrder"), Style->TileOrder);
	TransitionMID->SetScalarParameterValue(TEXT("GridSize"), Style->TileGridSize);
	if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>()) Reveal->StopAll();
	for (const auto* Rows : {&LeftRows, &RightRows})
	{
		for (UCommonTextBlock* Row : *Rows) if (Row) Row->SetRenderOpacity(0.0f);
	}
	if (!bToBlack) StartTextReveal(FMath::Clamp(Style->RebootDuration, 0.1f, 5.0f));
	SetRebootProgress(0.0f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return true;
}

void UTerRebootWidget::SetTransitionProgress(float CoveredAlpha)
{
	if (TransitionMID) TransitionMID->SetScalarParameterValue(TEXT("Progress"), CoveredAlpha);
	if (!bCovering) SetRebootProgress(1.0f - CoveredAlpha);
}

void UTerRebootWidget::EndTransition()
{
	if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>()) Reveal->StopAll();
	SetVisibility(ESlateVisibility::Collapsed);
	TransitionMID = nullptr;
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

void UTerRebootWidget::StartTextReveal(float Duration)
{
	// 기존 80% 지점의 종료 페이드 전까지 복호화할 수 있도록 줄 간 시작 간격을 배분한다.
	const float RevealTime = FMath::Max(0.0f, TextReveal.Duration)
		+ FMath::Max(0.0f, TextReveal.CompleteBlinkDuration);
	const float Window = FMath::Max(0.0f, Duration * 0.8f - RevealTime);
	for (const auto* Rows : {&LeftRows, &RightRows})
	{
		const float Interval = Window / FMath::Max(1, Rows->Num() - 1);
		for (int32 Index = 0; Index < Rows->Num(); ++Index)
		{
			if (UCommonTextBlock* Row = (*Rows)[Index])
			{
				Row->SetRenderOpacity(1.0f);
				UTerUIEffectLibrary::RevealWidgetText(this, Row, TextReveal, Index * Interval);
			}
		}
	}
}

void UTerRebootWidget::SetRebootProgress(float Progress)
{
	const float Fade = FMath::Clamp((1.0f - FMath::Clamp(Progress, 0.0f, 1.0f)) * 5.0f, 0.0f, 1.0f);
	for (UWidget* Group : {LeftTerminalFX.Get(), RightTerminalFX.Get()})
	{
		if (Group && !FMath::IsNearlyEqual(Group->GetRenderOpacity(), Fade)) Group->SetRenderOpacity(Fade);
	}
}
