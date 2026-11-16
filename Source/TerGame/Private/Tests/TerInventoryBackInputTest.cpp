#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerPauseMenuWidget.h"

class FTerInventoryOpenForBackTest : public IAutomationLatentCommand
{
public:
    explicit FTerInventoryOpenForBackTest(FAutomationTestBase* InTest) : Test(InTest)
    {
    }

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - StartedAt > 15.0)
        {
            Test->AddError(TEXT("Ter 플레이어와 인벤토리가 준비되지 않았다. HUDTest 맵에서 실행한다."));
            return true;
        }
        for (TObjectIterator<ATerPlayerController> It; It; ++It)
        {
            if (!It->GetWorld() || It->GetWorld()->WorldType != EWorldType::PIE || !It->GetPawn())
            {
                continue;
            }
            if (!It->IsPauseMenuOpen())
            {
                It->TogglePauseMenu();
            }
            for (TObjectIterator<UTerPauseMenuWidget> Menu; Menu; ++Menu)
            {
                if (Menu->GetWorld() == It->GetWorld() && Menu->IsActivated())
                {
                    Menu->ProcessEvent(Menu->FindFunctionChecked(TEXT("OpenInventory")), nullptr);
                    return true;
                }
            }
        }
        return false;
    }

private:
    FAutomationTestBase* Test;
    double StartedAt = FPlatformTime::Seconds();
};

// --- 실행 중인 PIE 인벤토리에 Slate 키를 전달해 포커스별 복귀를 검사한다.
class FTerInventoryBackInputCommand : public IAutomationLatentCommand
{
public:
    explicit FTerInventoryBackInputCommand(FAutomationTestBase* InTest) : Test(InTest)
    {
    }

    virtual bool Update() override
    {
        if (!Screen.IsValid() && Step == 0 && Case == 0)
        {
            for (TObjectIterator<UTerInventoryScreen> It; It; ++It)
            {
                if (It->GetWorld() && It->GetWorld()->WorldType == EWorldType::PIE && It->IsActivated())
                {
                    Screen = *It;
                    Panel = Cast<UTerInventoryPlayerWidget>(It->GetWidgetFromName(TEXT("PlayerPanel")));
                    // --- 진입 배경 완료 후 초기 Overview 설정이 끝난 다음 모듈을 선택한다.
                    NextStepAt = FPlatformTime::Seconds() + 2.0;
                    break;
                }
            }
        }
        if (!Screen.IsValid() || !Panel.IsValid() || !Screen->IsActivated())
        {
            Test->AddError(TEXT("검사 중 인벤토리가 종료됐다."));
            return true;
        }
        if (FPlatformTime::Seconds() < NextStepAt)
        {
            return false;
        }
        if (Step == 0)
        {
            Panel->SelectModulePhase(Phases[Case]);
            Step = 1;
        }
        else if (Step == 1)
        {
            if (Panel->CurrentModulePhase != Phases[Case])
            {
                Test->AddError(TEXT("Esc 검사 전에 요청한 모듈 화면으로 진입하지 못했다."));
                return true;
            }
            APlayerController* Player = Screen->GetOwningPlayer();
            FSlateApplication& Slate = FSlateApplication::Get();
            const int32 User = Slate.GetUserIndexForController(Player->GetLocalPlayer()->GetControllerId());
            UWidget* FocusTarget = Case == 0 ? Panel->GetNavigationFocusTarget() : Panel->GetWidgetFromName(TEXT("InventoryList"));
            if (Case == 2)
            {
                const UUserWidget* PreviousHint = Cast<UUserWidget>(Panel->GetWidgetFromName(TEXT("InventoryPreviousModuleHint")));
                FocusTarget = PreviousHint ? PreviousHint->GetWidgetFromName(TEXT("KeyHintButton")) : nullptr;
            }
            if (Case == 3)
            {
                Slate.SetUserFocus(User, Player->GetLocalPlayer()->ViewportClient->GetGameViewportWidget(),
                    EFocusCause::SetDirectly);
            }
            else if (FocusTarget)
            {
                Slate.SetUserFocus(User, FocusTarget->TakeWidget(), EFocusCause::SetDirectly);
            }
            else
            {
                Test->AddError(FString::Printf(TEXT("포커스 대상 없음: %d"), Case));
                return true;
            }
            const TSharedPtr<SWidget> FocusedWidget = Slate.GetUserFocusedWidget(User);
            if (!FocusedWidget)
            {
                Test->AddError(TEXT("Slate 포커스 설정 실패"));
                return true;
            }
            const bool bViewportFocusExpected = Case == 3
                || (Case == 2 && !FocusTarget->TakeWidget()->SupportsKeyboardFocus());
            Test->TestTrue(TEXT("요청한 영역 또는 비포커스 버튼의 뷰포트 포커스 확인"), bViewportFocusExpected
                ? FocusedWidget == Player->GetLocalPlayer()->ViewportClient->GetGameViewportWidget()
                : Screen->HasUserFocusedDescendants(Player));
            Test->AddInfo(FString::Printf(TEXT("Case %d, screen descendant focus=%d, focused=%s"), Case,
                Screen->HasUserFocusedDescendants(Player),
                *FocusedWidget->GetTypeAsString()));
            const FKeyEvent Key(EKeys::Escape, FModifierKeysState(), User, false, 0, 0);
            Slate.ProcessKeyDownEvent(Key);
            Slate.ProcessKeyUpEvent(Key);
            Step = 2;
        }
        else
        {
            Test->TestTrue(FString::Printf(TEXT("포커스 %d에서 Esc 한 번으로 전신샷 복귀"), Case),
                Panel->CurrentModulePhase == ETerInventoryModulePhase::None);
            if (++Case == UE_ARRAY_COUNT(Phases))
            {
                return true;
            }
            Step = 0;
        }
        NextStepAt = FPlatformTime::Seconds() + 2.0;
        return false;
    }

private:
    FAutomationTestBase* Test;
    TWeakObjectPtr<UTerInventoryScreen> Screen;
    TWeakObjectPtr<UTerInventoryPlayerWidget> Panel;
    int32 Case = 0;
    int32 Step = 0;
    double NextStepAt = 0.0;
    const ETerInventoryModulePhase Phases[4] = {ETerInventoryModulePhase::Character,
        ETerInventoryModulePhase::Burst, ETerInventoryModulePhase::Suget, ETerInventoryModulePhase::Weapon};
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInventoryBackInputTest, "Ter.UI.Inventory.BackInputRouting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInventoryBackInputTest::RunTest(const FString& Parameters)
{
    // --- 기존 CommonUI 기본 Back Action 미지정 로그는 이번 입력 회귀와 구분한다.
    AddExpectedError(TEXT("Cannot create action binding for widget"), EAutomationExpectedErrorFlags::Contains, 1);
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FTerInventoryOpenForBackTest(this));
    ADD_LATENT_AUTOMATION_COMMAND(FTerInventoryBackInputCommand(this));
    return true;
}

#endif
