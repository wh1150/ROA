#include "UI/FrontEnd/TerInventoryScreen.h"

#include "InputCoreTypes.h"
#include "Player/TerPlayerController.h"

UTerInventoryScreen::UTerInventoryScreen(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
    SetIsFocusable(true);
}

UWidget* UTerInventoryScreen::NativeGetDesiredFocusTarget() const
{
    return const_cast<UTerInventoryScreen*>(this);
}

void UTerInventoryScreen::RequestInventoryBack_Implementation()
{
    DeactivateWidget();
}

bool UTerInventoryScreen::NativeOnHandleBackAction()
{
    RequestInventoryBack();
    return true;
}

FReply UTerInventoryScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,
    const FKeyEvent& Event)
{
    const ATerPlayerController* Player = GetOwningPlayer<ATerPlayerController>();
    const bool bBackKey = Event.GetKey() == EKeys::Escape
        || Event.GetKey() == EKeys::Gamepad_FaceButton_Right;
    const bool bCloseKey = Player && Player->IsInventoryToggleKey(Event.GetKey());
    // Menu 입력에서는 게임 입력 대신 위젯이 닫기 키를 처리한다.
    if (bBackKey || bCloseKey)
    {
        if (!Event.IsRepeat())
        {
            if (bCloseKey)
            {
                DeactivateWidget();
            }
            else
            {
                RequestInventoryBack();
            }
        }
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}
