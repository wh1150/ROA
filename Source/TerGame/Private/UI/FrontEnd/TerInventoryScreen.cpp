#include "UI/FrontEnd/TerInventoryScreen.h"

#include "Camera/Mode/TerCameraMode.h"
#include "Camera/Modifier/TerCameraModifier_InventoryEntry.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "CommonInputSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Input/CommonUIActionRouterBase.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerController.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "UnrealClient.h"
#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

namespace TerInventoryNavigation
{
    const FName PreviousMapping(TEXT("InventoryPreviousModule"));
    const FName NextMapping(TEXT("InventoryNextModule"));
}

namespace TerInventoryScreenPrivate
{
    bool IsBackKey(const UTerInventoryScreen& Screen, const FKey& Key)
    {
        if (TerUIInput::IsActionKey(Screen, TerPlayerTags::Input_UI_Back, Key))
        {
            return true;
        }

        const ATerPlayerController* Player = Screen.GetOwningPlayer<ATerPlayerController>();
        return Player && Player->IsRestMenuOpen()
            && TerUIInput::IsActionKey(Screen, TerPlayerTags::Input_UI_Menu, Key);
    }

    // --- Slate가 소비하기 전에 활성 인벤토리의 뒤로 가기와 모듈 이동을 처리한다.
    class FMenuInputProcessor : public IInputProcessor
    {
    public:
        explicit FMenuInputProcessor(UTerInventoryScreen* InScreen) : Screen(InScreen)
        {
        }

        virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
        {
        }

        virtual bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
        {
            UTerInventoryScreen* Owner = Screen.Get();
            if (!Owner || !Owner->IsActivated())
            {
                return false;
            }
            APlayerController* Player = Owner->GetOwningPlayer();
            const ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
            if (!LocalPlayer || Slate.GetUserIndexForController(LocalPlayer->GetControllerId()) != Event.GetUserIndex())
            {
                return false;
            }
            const UGameViewportClient* Viewport = LocalPlayer->ViewportClient;
            // --- 에디터의 다른 패널 입력은 가로채지 않는다.
            if (GIsEditor && !Owner->HasUserFocus(Player) && !Owner->HasUserFocusedDescendants(Player)
                && (!Viewport || !Viewport->Viewport || !Viewport->Viewport->HasFocus()))
            {
                return false;
            }
            if (Owner->IsTutorialInventoryEntryPending())
            {
                return true;
            }
            if (!IsBackKey(*Owner, Event.GetKey()))
            {
                return Owner->HandleModuleNavigationKey(*LocalPlayer, Event);
            }
            if (const ATerPlayerController* Controller = Cast<ATerPlayerController>(Player);
                Controller && Controller->IsRestMenuOpen())
            {
                const UCommonUIActionRouterBase* Router = UCommonUIActionRouterBase::Get(*Owner);
                if (Controller->IsTransitionInputBlocked()
                    || (Router && Router->GetLeafmostActivatableWidget() && !Router->IsWidgetInActiveRoot(Owner)))
                {
                    return false;
                }
            }
            if (!Event.IsRepeat())
            {
                Owner->RequestInventoryBack();
            }
            return true;
        }

    private:
        TWeakObjectPtr<UTerInventoryScreen> Screen;
    };

    void UpdateCapturedInputType(const ULocalPlayer& LocalPlayer, const FKey& Key)
    {
        // --- Slate에서 먼저 소비한 입력도 공통 안내의 입력 장치에 반영한다.
        if (UCommonInputSubsystem* Input = UCommonInputSubsystem::Get(&LocalPlayer))
        {
            Input->SetCurrentInputType(Key.IsGamepadKey() ? ECommonInputType::Gamepad : ECommonInputType::MouseAndKeyboard);
        }
    }
}

bool UTerInventoryScreen::HandleModuleNavigationKey(const ULocalPlayer& LocalPlayer, const FKeyEvent& Event)
{
    if (!bModuleNavigationReady || !PlayerPanel)
    {
        return false;
    }
    const FKey& Key = Event.GetKey();
    // --- 방향·모듈 전환 키는 UI IMC의 매핑(플레이어 변경 포함)으로 판정한다.
    const EUINavigation Direction = TerUIInput::GetDirection(&LocalPlayer, Key);
    const bool bUp = Direction == EUINavigation::Up;
    const bool bDown = Direction == EUINavigation::Down;
    const bool bLeft = Direction == EUINavigation::Left;
    const bool bRight = Direction == EUINavigation::Right;
    if ((bUp || bDown || bLeft || bRight)
        && PlayerPanel->MoveOverviewModuleSelection(bUp || bLeft ? -1 : 1))
    {
        TerInventoryScreenPrivate::UpdateCapturedInputType(LocalPlayer, Key);
        return true;
    }
    if (((bUp || bDown) && PlayerPanel->MoveInventorySelection(bUp ? -1 : 1))
        || ((bLeft || bRight) && PlayerPanel->MoveSocketSelection(bLeft ? -1 : 1)))
    {
        TerInventoryScreenPrivate::UpdateCapturedInputType(LocalPlayer, Key);
        return true;
    }
    const bool bPrevious = TerUIInput::IsActionKey(&LocalPlayer, TerPlayerTags::Input_UI_InventoryModule_Previous, Key);
    if (!bPrevious && !TerUIInput::IsActionKey(&LocalPlayer, TerPlayerTags::Input_UI_InventoryModule_Next, Key))
    {
        return false;
    }
    if (!Event.IsRepeat())
    {
        PlayerPanel->CycleModulePhase(bPrevious ? -1 : 1);
        TerInventoryScreenPrivate::UpdateCapturedInputType(LocalPlayer, Key);
    }
    return true;
}

void UTerInventoryScreen::RegisterMenuInput()
{
    if (!MenuInputProcessor && FSlateApplication::IsInitialized())
    {
        MenuInputProcessor = MakeShared<TerInventoryScreenPrivate::FMenuInputProcessor>(this);
        FSlateApplication::Get().RegisterInputPreProcessor(MenuInputProcessor, EInputPreProcessorType::PreEngine);
    }
}

void UTerInventoryScreen::UnregisterMenuInput()
{
    if (MenuInputProcessor && FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().UnregisterInputPreProcessor(MenuInputProcessor);
    }
    MenuInputProcessor.Reset();
    bModuleNavigationReady = false;
}

UTerInventoryScreen::UTerInventoryScreen(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
    SetIsFocusable(false);
}

void UTerInventoryScreen::NativeOnActivated()
{
    BindTutorialInventoryEntry();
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
    RegisterMenuInput();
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
    }

    ApplyPendingInventoryEntrySlot();

    if (PlayerPanel)
    {
        bModuleNavigationReady = true;
        PlayerPanel->ReplayModuleLinks();
        PlayerPanel->ReplayInventoryText();
        PlayerPanel->RequestInventoryItemsEntrance();
        PlayerPanel->RequestNavigationFocus();
        RequestRefreshFocus();
    }
}

void UTerInventoryScreen::BindTutorialInventoryEntry()
{
    const APlayerState* PlayerState = GetOwningPlayerState();
    UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
    if (!Tutorial)
    {
        return;
    }

    const FGuid RunId = Tutorial->GetPendingInventoryEntryRunId();
    if (RunId.IsValid() && (!Tutorial->InventoryEntryScreen.IsValid() || Tutorial->InventoryEntryScreen == this))
    {
        Tutorial->InventoryEntryScreen = this;
        InventoryEntryTutorial = Tutorial;
        TutorialInventoryEntryRunId = RunId;
    }
}

void UTerInventoryScreen::ApplyPendingInventoryEntrySlot()
{
    ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
    if (!Controller)
    {
        ReportTutorialInventoryEntry(false);
        return;
    }

    const FGameplayTag EntrySlot = Controller->ConsumePendingInventoryEntrySlot(this);
    if (!EntrySlot.IsValid())
    {
        return;
    }

    if (PlayerPanel)
    {
        PlayerPanel->ApplyInventoryEntrySlot(EntrySlot);
    }
    else
    {
        ReportTutorialInventoryEntry(false);
    }
}

bool UTerInventoryScreen::IsTutorialInventoryEntryPending() const
{
    const UTerTutorialComponent* Tutorial = InventoryEntryTutorial.Get();
    return Tutorial && TutorialInventoryEntryRunId.IsValid()
        && Tutorial->GetPendingInventoryEntryRunId() == TutorialInventoryEntryRunId;
}

void UTerInventoryScreen::WaitForTutorialInventoryCamera(FGameplayTag ProfileTag)
{
    if (!IsTutorialInventoryEntryPending())
    {
        return;
    }

    const FGuid RunId = TutorialInventoryEntryRunId;
    if (!InventoryCamera.IsValid() || !ProfileTag.IsValid()
        || !InventoryCamera->SetCameraRequestProfile(InventoryCameraRequest, ProfileTag,
            FSimpleDelegate::CreateWeakLambda(this, [this, RunId]()
            {
                if (TutorialInventoryEntryRunId == RunId)
                {
                    ReportTutorialInventoryEntry(true);
                }
            })))
    {
        ReportTutorialInventoryEntry(false);
        return;
    }

    TutorialInventoryCameraProfile = ProfileTag;
}

void UTerInventoryScreen::ReportTutorialInventoryEntry(bool bEntered)
{
    if (UTerTutorialComponent* Tutorial = InventoryEntryTutorial.Get())
    {
        Tutorial->NotifyInventoryEntryResult(TutorialInventoryEntryRunId, bEntered);
    }
}

void UTerInventoryScreen::ClearTutorialInventoryEntry()
{
    TutorialInventoryEntryRunId.Invalidate();
    InventoryEntryTutorial.Reset();
    if (PlayerPanel)
    {
        PlayerPanel->PendingInventoryEntrySlot = FGameplayTag();
    }
    if (InventoryCamera.IsValid() && TutorialInventoryCameraProfile.IsValid())
    {
        InventoryCamera->SetCameraRequestProfile(InventoryCameraRequest, TutorialInventoryCameraProfile);
    }
    TutorialInventoryCameraProfile = FGameplayTag();
}

void UTerInventoryScreen::NativeOnDeactivated()
{
    ReportTutorialInventoryEntry(false);
    UnregisterMenuInput();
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
    ReportTutorialInventoryEntry(false);
    const APlayerState* PlayerState = GetOwningPlayerState();
    if (UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr)
    {
        Tutorial->NotifyScreenClosed(TerMenuAccessTags::Screen_Inventory);
    }

    UGameInstance* GameInstance = GetGameInstance();
    if (UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
    {
        Manager->ForgetExtensionWidget(this);
    }

    UnregisterMenuInput();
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
    TutorialInventoryCameraProfile = FGameplayTag();
    return InventoryCamera.IsValid() && InventoryCamera->SetCameraRequestProfile(
        InventoryCameraRequest, ProfileTag.IsValid() ? ProfileTag : InventoryCameraProfile);
}

UWidget* UTerInventoryScreen::NativeGetDesiredFocusTarget() const
{
    return PlayerPanel ? PlayerPanel->GetNavigationFocusTarget() : nullptr;
}

void UTerInventoryScreen::RequestInventoryBack_Implementation()
{
    if (IsTutorialInventoryEntryPending())
    {
        return;
    }

    // --- 목록 포커스와 관계없이 소켓 상세에서 전신 모듈링크 선택으로 복귀한다.
    if (PlayerPanel && PlayerPanel->CurrentModulePhase != ETerInventoryModulePhase::None)
    {
        PlayerPanel->SelectModulePhase(ETerInventoryModulePhase::None);
    }
    else
    {
        UGameInstance* GameInstance = GetGameInstance();
        if (UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
        {
            Manager->ForgetExtensionWidget(this);
        }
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
    const bool bBackKey = TerInventoryScreenPrivate::IsBackKey(*this, Event.GetKey());
    // Menu 입력에서는 게임 입력 대신 위젯이 닫기 키를 처리한다.
    if (bBackKey)
    {
        if (!Event.IsRepeat())
        {
            RequestInventoryBack();
        }
        return FReply::Handled();
    }
    if (bModuleNavigationReady && PlayerPanel
        && FSlateApplication::Get().GetNavigationActionFromKey(Event) == EUINavigationAction::Accept
        && PlayerPanel->HandleInventoryItemConfirm(Event.IsRepeat()))
    {
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}
