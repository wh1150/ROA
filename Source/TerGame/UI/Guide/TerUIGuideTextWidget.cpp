#include "UI/Guide/TerUIGuideTextWidget.h"

#include "CommonRichTextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Widget.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/Tutorial/TerTutorialTags.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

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

void UTerUIGuideTextWidget::HandleGuideChanged(FGameplayTag, const FTerUIGuideChangedMessage& Message)
{
	if (Message.PlayerState == GetOwningPlayerState())
	{
		RefreshGuideText();
	}
}

void UTerUIGuideTextWidget::RefreshGuideText()
{
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwningPlayerState());
	const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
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

	if (NextHint)
	{
		NextHint->SetVisibility(bIsExplanationStep ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	const bool bShowText = GuideText && Step && !Step->Text.IsEmpty();
	if (GuideText)
	{
		GuideText->SetVisibility(bShowText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (!bShowText && !bIsExplanationStep)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (bShowText)
	{
		if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(GuideText->Slot))
		{
			const FVector2D Position = Step->TextScreenPosition.ClampAxes(0.0, 1.0);
			TextSlot->SetAnchors(FAnchors(Position.X, Position.Y));
			TextSlot->SetPosition(FVector2D::ZeroVector);
		}

		GuideText->SetText(Step->Text);
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UTerUIGuideTextWidget::HandleNextHintClicked()
{
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwningPlayerState());
	if (UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr)
	{
		Tutorial->NotifyUIActionPerformed(TerPlayerTags::Input_UI_Confirm, NAME_None);
	}
}
