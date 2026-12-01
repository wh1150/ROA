#include "UI/Guide/TerUIGuideTextWidget.h"

#include "CommonRichTextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Widget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/Tutorial/TerTutorialTags.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Guide/TerUIGuideLayout.h"
#include "UI/TerUIActivatableWidget.h"

namespace TerUIGuideTextWidgetPrivate
{
	// --- M_UIGuideDim 파라미터 이름.
	const FName HighlightCountParam(TEXT("HighlightCount"));
	const FName LayerSizeParam(TEXT("LayerSize"));
	const FName HighlightParams[FTerUIGuideStep::MaxHighlights] = {
		FName(TEXT("Highlight0")), FName(TEXT("Highlight1")), FName(TEXT("Highlight2")), FName(TEXT("Highlight3"))};

	const UTerTutorialComponent* FindTutorial(const UUserWidget& Widget)
	{
		const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(Widget.GetOwningPlayerState());
		return PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
	}
}

UTerUIGuideTextWidget::UTerUIGuideTextWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(false);
	bSupportsActivationFocus = false;
}

void UTerUIGuideTextWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (NextHint)
	{
		NextHint->SetHint(ETerUIKeyHint::Confirm);
		NextHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleNextHintClicked);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		GuideListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerTutorialTags::Message_UIGuideChanged, this, &ThisClass::HandleGuideChanged);
	}
	RefreshGuideText();
}

void UTerUIGuideTextWidget::NativeDestruct()
{
	GuideListener.Unregister();
	if (NextHint)
	{
		NextHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleNextHintClicked);
	}

	Super::NativeDestruct();
}

void UTerUIGuideTextWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// --- 둥근 모서리 비율 보정에 쓰는 레이어 크기는 바뀔 때만 넣는다.
	if (bHighlightsActive && DimMaterial && DimLayer)
	{
		const FVector2D LayerSize = DimLayer->GetCachedGeometry().GetLocalSize();
		if (!LayerSize.Equals(LastLayerSize))
		{
			LastLayerSize = LayerSize;
			DimMaterial->SetVectorParameterValue(TerUIGuideTextWidgetPrivate::LayerSizeParam,
				FLinearColor(LayerSize.X, LayerSize.Y, 0.f, 0.f));
		}
	}

	if (bAttachActive)
	{
		UpdateAttachedTextPanel(MyGeometry);
	}
}

void UTerUIGuideTextWidget::HandleGuideChanged(FGameplayTag, const FTerUIGuideChangedMessage& Message)
{
	if (Message.PlayerState == GetOwningPlayerState())
	{
		RefreshGuideText();
	}
}

void UTerUIGuideTextWidget::RefreshGuideText()
{
	const UTerTutorialComponent* Tutorial = TerUIGuideTextWidgetPrivate::FindTutorial(*this);
	const FTerUIGuideStep* Step = Tutorial ? Tutorial->GetCurrentGuideStep() : nullptr;
	const bool bIsExplanationStep = Step && !Step->CompleteOn.Action.IsValid();
	const bool bIsDimmed = bIsExplanationStep && Step->bDimBackground;

	if (InputBlocker)
	{
		InputBlocker->SetVisibility(bIsDimmed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (DimLayer)
	{
		DimLayer->SetVisibility(bIsDimmed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	ApplyHighlights(Step, bIsDimmed);

	if (NextHint)
	{
		NextHint->SetVisibility(bIsExplanationStep ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	const bool bShowText = GuideText && Step && !Step->Text.IsEmpty();
	if (GuideText)
	{
		GuideText->SetVisibility(bShowText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	bAttachActive = false;
	bWarnedMissingTarget = false;
	if (!bShowText && !bIsExplanationStep)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (TextBackground)
	{
		TextBackground->SetVisibility(bIsDimmed ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (TextBoxSize && Step)
	{
		if (Step->TextBoxSize.X > 0.0) { TextBoxSize->SetWidthOverride(Step->TextBoxSize.X); }
		else { TextBoxSize->ClearWidthOverride(); }
		if (Step->TextBoxSize.Y > 0.0) { TextBoxSize->SetHeightOverride(Step->TextBoxSize.Y); }
		else { TextBoxSize->ClearHeightOverride(); }
	}

	if (bShowText)
	{
		GuideText->SetText(Step->Text);
	}

	if (Step)
	{
		FallbackPosition = Step->TextScreenPosition.ClampAxes(0.0, 1.0);
		PlaceTextPanel(FallbackPosition, FVector2D(0.5, 0.5), FVector2D::ZeroVector);

		if (Step->bAttachToWidget)
		{
			AttachTarget = Step->TargetWidget;
			AttachSide = Step->AttachSide;
			AttachPadding = Step->AttachPadding;
			bAttachActive = !AttachTarget.IsNone();
			if (!bAttachActive)
			{
				UE_LOG(LogTer, Warning, TEXT("UI guide text box is attached to a widget but Target Widget is empty. Using Text Screen Position."));
			}
		}
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UTerUIGuideTextWidget::ApplyHighlights(const FTerUIGuideStep* Step, bool bDimmed)
{
	using namespace TerUIGuideTextWidgetPrivate;

	UImage* DimImage = Cast<UImage>(DimLayer);
	const int32 Count = bDimmed && Step ? FMath::Min(Step->Highlights.Num(), FTerUIGuideStep::MaxHighlights) : 0;
	bHighlightsActive = DimImage && Count > 0;
	if (!DimImage || (Count == 0 && !DimMaterial))
	{
		return;
	}

	if (!DimMaterial)
	{
		DimMaterial = DimImage->GetDynamicMaterial();
		LastLayerSize = FVector2D::ZeroVector;
	}
	if (!DimMaterial)
	{
		return;
	}

	DimMaterial->SetScalarParameterValue(HighlightCountParam, static_cast<float>(Count));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FTerUIGuideScreenRect& Rect = Step->Highlights[Index];
		DimMaterial->SetVectorParameterValue(HighlightParams[Index], FLinearColor(
			FMath::Clamp(FMath::Min(Rect.Min.X, Rect.Max.X), 0.0, 1.0), FMath::Clamp(FMath::Min(Rect.Min.Y, Rect.Max.Y), 0.0, 1.0),
			FMath::Clamp(FMath::Max(Rect.Min.X, Rect.Max.X), 0.0, 1.0), FMath::Clamp(FMath::Max(Rect.Min.Y, Rect.Max.Y), 0.0, 1.0)));
	}
}

void UTerUIGuideTextWidget::UpdateAttachedTextPanel(const FGeometry& MyGeometry)
{
	UWidget* Panel = GetTextPanel();
	if (!Panel)
	{
		return;
	}

	UWidget* Target = FindAttachTarget();
	if (!Target)
	{
		if (!bWarnedMissingTarget)
		{
			bWarnedMissingTarget = true;
			const UTerTutorialComponent* Tutorial = TerUIGuideTextWidgetPrivate::FindTutorial(*this);
			UE_LOG(LogTer, Warning, TEXT("UI guide text box target '%s' was not found or is not visible on screen '%s'. Using Text Screen Position."),
				*AttachTarget.ToString(), Tutorial ? *Tutorial->GetActiveGuideScreen().ToString() : TEXT("None"));
		}
		PlaceTextPanel(FallbackPosition, FVector2D(0.5, 0.5), FVector2D::ZeroVector);
		return;
	}

	const FSlateRect Bounds = Target->GetCachedGeometry().GetRenderBoundingRect();
	const FBox2D TargetBox(MyGeometry.AbsoluteToLocal(Bounds.GetTopLeft()), MyGeometry.AbsoluteToLocal(Bounds.GetBottomRight()));
	const FVector2D Position = TerUIGuideLayout::ComputeAttachedPosition(
		TargetBox, Panel->GetDesiredSize(), AttachSide, AttachPadding, MyGeometry.GetLocalSize());
	PlaceTextPanel(FVector2D::ZeroVector, FVector2D::ZeroVector, Position);
}

UWidget* UTerUIGuideTextWidget::FindAttachTarget() const
{
	const UTerTutorialComponent* Tutorial = TerUIGuideTextWidgetPrivate::FindTutorial(*this);
	const ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
	const UTerUIActivatableWidget* Screen = Tutorial && Controller
		? Controller->FindMenuScreenWidget(Tutorial->GetActiveGuideScreen())
		: nullptr;
	UWidget* Target = TerUIGuideLayout::FindTargetWidget(Screen, AttachTarget);
	if (!Target || !Target->GetCachedWidget().IsValid() || !Target->IsVisible())
	{
		return nullptr;
	}

	const FVector2D Size = Target->GetCachedGeometry().GetLocalSize();
	return Size.X > 0.0 && Size.Y > 0.0 ? Target : nullptr;
}

void UTerUIGuideTextWidget::PlaceTextPanel(const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Position)
{
	UWidget* Panel = GetTextPanel();
	UCanvasPanelSlot* PanelSlot = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
	if (!PanelSlot)
	{
		return;
	}

	// --- 매 틱 호출되므로 값이 같으면 레이아웃을 건드리지 않는다.
	const FAnchorData& Layout = PanelSlot->GetLayout();
	const FAnchors Anchors(Anchor.X, Anchor.Y);
	if (Layout.Anchors.Minimum != Anchors.Minimum || Layout.Anchors.Maximum != Anchors.Maximum)
	{
		PanelSlot->SetAnchors(Anchors);
	}
	if (!Layout.Alignment.Equals(Alignment))
	{
		PanelSlot->SetAlignment(Alignment);
	}
	if (!PanelSlot->GetPosition().Equals(Position, 0.5))
	{
		PanelSlot->SetPosition(Position);
	}
}

UWidget* UTerUIGuideTextWidget::GetTextPanel() const
{
	return TextPanel ? TextPanel.Get() : static_cast<UWidget*>(GuideText.Get());
}

void UTerUIGuideTextWidget::HandleNextHintClicked()
{
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwningPlayerState());
	if (UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr)
	{
		Tutorial->NotifyUIActionPerformed(TerPlayerTags::Input_UI_Confirm, NAME_None);
	}
}
