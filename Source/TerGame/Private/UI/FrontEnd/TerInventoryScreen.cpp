#include "UI/FrontEnd/TerInventoryScreen.h"

#include "Camera/Mode/TerCameraMode.h"
#include "Camera/Modifier/TerCameraModifier_InventoryEntry.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

UTerInventoryScreen::UTerInventoryScreen(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
    SetIsFocusable(false);
}

void UTerInventoryScreen::NativeOnActivated()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->RegisterInventoryScreen(this);
    }
    ReleaseInventoryEntry();
    ReleaseInventoryCamera();
    if (InventoryCameraMode)
    {
        InventoryCamera = UTerCameraComponent::FindCameraComponent(GetOwningPlayerPawn());
        if (InventoryCamera.IsValid())
        {
            InventoryCameraRequest = InventoryCamera->PushCameraRequest(
                InventoryCameraMode, TerCameraTags::Request_UI, InventoryCameraProfile);
        }
    }
    // BP의 OnActivated 초기화부터 전신/소켓 프로필을 변경할 수 있게 요청을 먼저 만든다.
    Super::NativeOnActivated();
    if (PlayerPanel)
    {
        PlayerPanel->RequestNavigationFocus();
    }
    if (!BeginInventoryEntry())
    {
        StartPlayerPresentation();
    }
}

void UTerInventoryScreen::StartPlayerPresentation()
{
    if (PlayerPanel)
    {
        PlayerPanel->InitializeModulePhases();
        PlayerPanel->ReplayModuleLinks();
        PlayerPanel->ReplayInventoryText();
        PlayerPanel->RequestNavigationFocus();
        RequestRefreshFocus();
    }
}

void UTerInventoryScreen::NativeOnDeactivated()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->UnregisterInventoryScreen(this);
    }
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(EntryTimer);
    ReleaseInventoryCamera();
    Super::NativeOnDeactivated();
    if (UTerCameraModifier_InventoryEntry* Modifier = EntryModifier.Get())
    {
        Modifier->BeginExit();
    }
    // 종료 효과는 카메라가 소유한다. 위젯이 제거되어도 완료 시점까지 유지한다.
    EntryModifier.Reset();
}

void UTerInventoryScreen::NativeDestruct()
{
    if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
    {
        Controller->UnregisterInventoryScreen(this);
    }
    ReleaseInventoryEntry();
    ReleaseInventoryCamera();
    Super::NativeDestruct();
}

bool UTerInventoryScreen::BeginInventoryEntry()
{
    APlayerController* Player = GetOwningPlayer();
    APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager : nullptr;
    APawn* Pawn = Player ? Player->GetPawn() : nullptr;
    if (!Pawn) return false;
    if (!EntryBackgroundMaterial || !EntryBackgroundMaterial->IsPostProcessMaterial() || !Camera || !GetWorld())
    {
        return false;
    }
    if (UTerCameraModifier_InventoryEntry* Previous = Cast<UTerCameraModifier_InventoryEntry>(
        Camera->FindCameraModifierByClass(UTerCameraModifier_InventoryEntry::StaticClass())))
    {
        Previous->FinishEffect();
    }
    UTerCameraModifier_InventoryEntry* Modifier = Cast<UTerCameraModifier_InventoryEntry>(
        Camera->AddNewCameraModifier(UTerCameraModifier_InventoryEntry::StaticClass()));
    if (!Modifier)
    {
        return false;
    }
    UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(EntryBackgroundMaterial, this);
    // 진입 순간 조종 캐릭터 중심을 고정해 카메라 시퀀스 이동과 독립적으로 확산한다.
    const FVector Origin = Pawn->GetActorLocation();
    Material->SetVectorParameterValue(TEXT("WaveOriginWorld"), FLinearColor(Origin.X, Origin.Y, Origin.Z, 0.0f));
    Material->SetScalarParameterValue(TEXT("WaveRadiusWorld"), FMath::Max(1.0f, EntryWaveRadiusWorld));
    Material->SetScalarParameterValue(TEXT("EntryStartTime"), GetWorld()->GetTimeSeconds());
    Material->SetScalarParameterValue(TEXT("DesaturationDuration"), FMath::Max(0.0f, DesaturationDuration));
    Material->SetScalarParameterValue(TEXT("PixelFillDelay"), FMath::Max(0.0f, PixelFillDelay));
    Material->SetScalarParameterValue(TEXT("PixelFillDuration"), FMath::Max(0.0f, PixelFillDuration));
    const float TimelineDuration = FMath::Max(FMath::Max(0.0f, DesaturationDuration),
        FMath::Max(0.0f, PixelFillDelay) + FMath::Max(0.0f, PixelFillDuration));
    Modifier->Initialize(Material, PlayerPanel, Pawn, TimelineDuration);
    EntryModifier = Modifier;
    OnInventoryEntryStarted();
    const float Duration = TimelineDuration + FMath::Max(0.0f, ContentRevealDelay);
    if (Duration > 0.0f)
    {
        GetWorld()->GetTimerManager().SetTimer(EntryTimer, this, &ThisClass::FinishInventoryEntry, Duration);
    }
    else
    {
        FinishInventoryEntry();
    }
    return true;
}

void UTerInventoryScreen::FinishInventoryEntry()
{
    if (!IsActivated()) return;
    OnInventoryEntryFinished();
    StartPlayerPresentation();
}

void UTerInventoryScreen::ReleaseInventoryEntry()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(EntryTimer);
    if (UTerCameraModifier_InventoryEntry* Modifier = EntryModifier.Get())
    {
        Modifier->FinishEffect();
    }
    EntryModifier.Reset();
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
    return PlayerPanel ? PlayerPanel->GetNavigationFocusTarget() : nullptr;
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
