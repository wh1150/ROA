#include "UI/TerUIActivatableWidget.h"

UTerUIActivatableWidget::UTerUIActivatableWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTerUIActivatableWidget::NativeOnActivated()
{
	Super::NativeOnActivated();
	ReceiveBindViewModel();
}

TOptional<FUIInputConfig> UTerUIActivatableWidget::GetDesiredInputConfig() const
{
	switch (InputConfig)
	{
	case ETerUIWidgetInputMode::GameAndMenu:
		return FUIInputConfig(ECommonInputMode::All, GameMouseCaptureMode);
	case ETerUIWidgetInputMode::Game:
		return FUIInputConfig(ECommonInputMode::Game, GameMouseCaptureMode);
	case ETerUIWidgetInputMode::Menu:
		return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture);
	case ETerUIWidgetInputMode::Default:
	default:
		return TOptional<FUIInputConfig>();
	}
}
