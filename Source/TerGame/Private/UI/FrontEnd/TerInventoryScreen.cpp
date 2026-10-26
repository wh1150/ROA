#include "UI/FrontEnd/TerInventoryScreen.h"

#include "Camera/Mode/TerCameraMode.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

UTerInventoryScreen::UTerInventoryScreen(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
    SetIsFocusable(true);
}

void UTerInventoryScreen::NativeOnActivated()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->RegisterInventoryScreen(this);
    }
    ReleaseInventoryCamera();
    if (InventoryCameraMode)
    {
        InventoryCamera = UTerCameraComponent::FindCameraComponent(GetOwningPlayerPawn());
        if (InventoryCamera.IsValid())
        {
            InventoryCameraRequest = InventoryCamera->PushCameraRequest(
                InventoryCameraMode, InventoryCameraProfile, ETerCameraRequestPriority::UI);
        }
    }
    // BP의 OnActivated 초기화부터 전신/소켓 프로필을 변경할 수 있게 요청을 먼저 만든다.
    Super::NativeOnActivated();
    if (PlayerPanel)
    {
        PlayerPanel->InitializeModulePhases();
        PlayerPanel->ReplayModuleLinks();
    }
}

void UTerInventoryScreen::NativeOnDeactivated()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->UnregisterInventoryScreen(this);
    }
    ReleaseInventoryCamera();
    Super::NativeOnDeactivated();
}

void UTerInventoryScreen::NativeDestruct()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->UnregisterInventoryScreen(this);
    }
    ReleaseInventoryCamera();
    Super::NativeDestruct();
}

void UTerInventoryScreen::ReleaseInventoryCamera()
{
    if (InventoryCamera.IsValid())
    {
        InventoryCamera->RemoveCameraRequest(InventoryCameraRequest);
    }
    InventoryCameraRequest.Reset();
    InventoryCamera.Reset();
}

bool UTerInventoryScreen::SetInventoryCameraProfile(FGameplayTag ProfileTag)
{
    return InventoryCamera.IsValid() && InventoryCamera->SetCameraRequestProfile(
        InventoryCameraRequest, ProfileTag.IsValid() ? ProfileTag : InventoryCameraProfile);
}

UWidget* UTerInventoryScreen::NativeGetDesiredFocusTarget() const
{
    return const_cast<UTerInventoryScreen*>(this);
}

void UTerInventoryScreen::RequestInventoryBack_Implementation()
{
    if (PlayerPanel && PlayerPanel->ReturnToSocketSelection())
    {
        return;
    }
    if (PlayerPanel && PlayerPanel->CurrentModulePhase != ETerInventoryModulePhase::None)
    {
        PlayerPanel->SelectModulePhase(ETerInventoryModulePhase::None);
    }
    else
    {
        DeactivateWidget();
    }
}

bool UTerInventoryScreen::NativeOnHandleBackAction()
{
    RequestInventoryBack();
    return true;
}

FReply UTerInventoryScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,
    const FKeyEvent& Event)
{
    const bool bBackKey = Event.GetKey() == EKeys::Escape
        || Event.GetKey() == EKeys::Gamepad_FaceButton_Right;
    // Menu 입력에서는 게임 입력 대신 위젯이 닫기 키를 처리한다.
    if (bBackKey)
    {
        if (!Event.IsRepeat())
        {
            RequestInventoryBack();
        }
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}
