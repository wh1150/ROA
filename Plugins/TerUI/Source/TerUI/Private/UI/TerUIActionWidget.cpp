#include "UI/TerUIActionWidget.h"

#include "CommonInputBaseTypes.h"
#include "CommonInputSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"

FSlateBrush UTerUIActionWidget::GetIcon() const
{
	if (AssociatedInputAction)
	{
		if (const UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem = GetEnhancedInputSubsystem())
		{
			const TArray<FKey> BoundKeys = EnhancedInputSubsystem->QueryKeysMappedToAction(AssociatedInputAction);
			FSlateBrush SlateBrush;

			const UCommonInputSubsystem* CommonInputSubsystem = GetInputSubsystem();
			if (!BoundKeys.IsEmpty()
				&& CommonInputSubsystem
				&& UCommonInputPlatformSettings::Get()->TryGetInputBrush(
					SlateBrush,
					BoundKeys[0],
					CommonInputSubsystem->GetCurrentInputType(),
					CommonInputSubsystem->GetCurrentGamepadName()))
			{
				return SlateBrush;
			}
		}
	}

	return Super::GetIcon();
}

bool UTerUIActionWidget::ShouldUpdateActionWidgetIcon() const
{
	return AssociatedInputAction != nullptr || Super::ShouldUpdateActionWidgetIcon();
}

UEnhancedInputLocalPlayerSubsystem* UTerUIActionWidget::GetEnhancedInputSubsystem() const
{
	const UWidget* BoundWidget = DisplayedBindingHandle.GetBoundWidget();
	if (const ULocalPlayer* BindingOwner = BoundWidget ? BoundWidget->GetOwningLocalPlayer() : GetOwningLocalPlayer())
	{
		return BindingOwner->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	}

	return nullptr;
}
