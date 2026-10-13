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

bool UTerInventoryScreen::NativeOnHandleBackAction()
{
    DeactivateWidget();
    return true;
}

FReply UTerInventoryScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,
    const FKeyEvent& Event)
{
    const ATerPlayerController* Player = GetOwningPlayer<ATerPlayerController>();
    const bool bCloseKey = Event.GetKey() == EKeys::Escape
        || (Player && Player->IsInventoryToggleKey(Event.GetKey()));
    // Menu 입력과 일시정지 중에는 게임 입력 대신 위젯이 닫기 키를 처리한다.
    if (bCloseKey)
    {
        if (!Event.IsRepeat()) DeactivateWidget();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}
