#include "UI/Guide/TerUIGuideTextWidget.h"

#include "CommonRichTextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerState.h"

UTerUIGuideTextWidget::UTerUIGuideTextWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(false);
	bSupportsActivationFocus = false;
}

void UTerUIGuideTextWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		GuideListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerMenuAccessTags::Message_UIGuideChanged, this, &ThisClass::HandleGuideChanged);
	}
	RefreshGuideText();
}

void UTerUIGuideTextWidget::NativeDestruct()
{
	GuideListener.Unregister();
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
	const UTerFeatureAccessComponent* Access = PlayerState ? PlayerState->FindComponentByClass<UTerFeatureAccessComponent>() : nullptr;
	const FTerUIGuideStep* Step = Access ? Access->GetCurrentGuideStep() : nullptr;
	if (!GuideText || !Step || Step->Text.IsEmpty())
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(GuideText->Slot))
	{
		const FVector2D Position = Step->TextScreenPosition.ClampAxes(0.0, 1.0);
		TextSlot->SetAnchors(FAnchors(Position.X, Position.Y));
		TextSlot->SetPosition(FVector2D::ZeroVector);
	}
	GuideText->SetText(Step->Text);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}
