#include "Misc/AutomationTest.h"
#include "Boss/TerBossArmorComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerArmorShieldTest, "Ter.UI.TargetInfo.ArmorShields",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerArmorShieldTest::RunTest(const FString& Parameters)
{
    // R1(D4, D12): 엔트리 게이지 값만 제공하고 쉴드 아이콘 호환 목록은 비워 둔다.
    FBossArmorEntryState State;
    State.EntryId = TEXT("Head");
    State.DisplayName = FText::FromString(TEXT("Head"));
    State.CurrentArmor = 30.0f;
    State.MaxArmor = 60.0f;

    UTerArmorInfoViewModel* Model = NewObject<UTerArmorInfoViewModel>();
    Model->Initialize(nullptr, State);
    TestEqual(TEXT("Current gauge"), Model->CurrentArmor, 30.0f);
    TestEqual(TEXT("Max gauge"), Model->MaxArmor, 60.0f);
    TestEqual(TEXT("Ratio"), Model->Ratio, 0.5f);
    TestFalse(TEXT("Partial gauge is not depleted"), Model->bDepleted);
    TestEqual(TEXT("No compatibility icons are generated"), Model->Shields.Num(), 0);

    int32 RatioNotifications = 0;
    Model->AddFieldValueChangedDelegate(UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Ratio,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&RatioNotifications](UObject*, UE::FieldNotification::FFieldId) { ++RatioNotifications; }));
    Model->SetArmorData(State);
    TestEqual(TEXT("Same state does not notify"), RatioNotifications, 0);

    // 범위 밖 값은 클램프, 최대 0은 비율 0·파괴.
    State.CurrentArmor = 90.0f;
    Model->SetArmorData(State);
    TestEqual(TEXT("Current clamps to max"), Model->CurrentArmor, 60.0f);
    TestEqual(TEXT("Clamped ratio is one"), Model->Ratio, 1.0f);
    State.CurrentArmor = -5.0f;
    Model->SetArmorData(State);
    TestEqual(TEXT("Negative current clamps to zero"), Model->CurrentArmor, 0.0f);
    TestTrue(TEXT("Zero gauge is depleted"), Model->bDepleted);
    State.CurrentArmor = 0.0f;
    State.MaxArmor = 0.0f;
    Model->SetArmorData(State);
    TestEqual(TEXT("Zero max gives zero ratio"), Model->Ratio, 0.0f);
    State.CurrentArmor = std::numeric_limits<float>::quiet_NaN();
    State.MaxArmor = 10.0f;
    Model->SetArmorData(State);
    TestEqual(TEXT("Non-finite current becomes zero"), Model->CurrentArmor, 0.0f);

    // 위젯이 남은 호환 목록을 넣어 둬도 다음 갱신에서 비워진다.
    Model->Shields.Add(NewObject<UTerArmorShieldViewModel>(Model));
    State.CurrentArmor = 5.0f;
    Model->SetArmorData(State);
    TestEqual(TEXT("Stale compatibility icons are cleared"), Model->Shields.Num(), 0);
    Model->AdvanceDissolve(1.0f, 1.0f);

    FVector Min, Max;
    TestFalse(TEXT("Bounds without a target view model fail safely"), Model->GetWorldBounds(Min, Max));
    TestNull(TEXT("Target actor without a target view model is null"), Model->GetTargetActor());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerArmorSignalLossTest, "Ter.UI.TargetInfo.ArmorSignalLoss",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerArmorSignalLossTest::RunTest(const FString& Parameters)
{
    FBossArmorEntryState State;
    State.EntryId = TEXT("TEST_Arm");
    State.DisplayName = FText::FromString(TEXT("TEST Arm"));
    State.CurrentArmor = 20.0f;
    State.MaxArmor = 20.0f;
    UTerArmorInfoViewModel* Model = NewObject<UTerArmorInfoViewModel>();
    Model->Initialize(nullptr, State);
    UTerArmorInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    UVerticalBox* Panel = NewObject<UVerticalBox>(Armor);
    UTextBlock* Name = NewObject<UTextBlock>(Armor);
    const FSlateColor OriginalColor(FLinearColor(0.2f, 0.4f, 0.7f, 0.8f));
    Name->SetColorAndOpacity(OriginalColor);
    Panel->AddChildToVerticalBox(Name);
    const TSharedRef<SWidget> Slate = Panel->TakeWidget();
    Armor->InfoPanel = Panel;
    Armor->ArmorName = Name;
    Armor->bHasInfoPosition = true;
    Armor->SignalLossRevealDuration = 0.2f;
    Armor->SignalLossHoldDuration = 1.0f;
    Armor->TextAppearBlinkDuration = 0.0f;
    Armor->TextCompleteBlinkDuration = 0.0f;
    Armor->SetArmorViewModel(Model);
    UUserWidget* Root = NewObject<UTerHUDSurfaceWidget>();
    Armor->SetHUDRoot(Root);

    State.CurrentArmor = 10.0f;
    Model->SetArmorData(State);
    TestFalse(TEXT("One remaining shield does not lose signal"), Armor->UpdateSignalLoss(0.0f));
    State.CurrentArmor = 0.0f;
    Model->SetArmorData(State);
    TestTrue(TEXT("Empty gauge is depleted"), Model->bDepleted);
    TestTrue(TEXT("Signal loss replaces normal armor updates"), Armor->UpdateSignalLoss(0.0f));
    TestTrue(TEXT("Signal loss starts red during decryption"),
        Name->GetColorAndOpacity() == FSlateColor(FLinearColor::Red));
    Armor->SignalLossColor = FLinearColor(0.9f, 0.2f, 0.1f, 1.0f);
    TestTrue(TEXT("The existing name line displays signal-loss typography"),
        Armor->TextLines.Last().FinalText.EqualTo(Armor->SignalLossText));
    Armor->UpdateSignalLoss(0.1f);
    TestTrue(TEXT("BP color changes apply without restarting signal loss"),
        Name->GetColorAndOpacity() == FSlateColor(Armor->SignalLossColor));
    Armor->SetArmorDisplayName(Model->DisplayName);
    Armor->UpdateSignalLoss(0.0f);
    TestEqual(TEXT("Pause and repeated model refresh do not restart or advance"),
        Armor->SignalLossElapsed, 0.1f);
    Armor->UpdateSignalLoss(0.1f);
    TestTrue(TEXT("Signal loss resolves with the independent duration"),
        Name->GetText().EqualTo(Armor->SignalLossText));
    Armor->UpdateSignalLoss(0.99f);
    TestFalse(TEXT("Panel stays for the complete hold after decryption"),
        Armor->IsSignalLossCollapsed());
    Armor->UpdateSignalLoss(0.02f);
    TestFalse(TEXT("Fade starts after hold without collapsing"), Armor->IsSignalLossCollapsed());
    Armor->UpdateSignalLoss(Armor->SignalLossFadeDuration * 0.5f);
    TestTrue(TEXT("Signal loss fades before collapse"),
        Armor->GetRenderOpacity() > 0.0f && Armor->GetRenderOpacity() < 1.0f);
    const float PausedOpacity = Armor->GetRenderOpacity();
    Armor->UpdateSignalLoss(0.0f);
    TestEqual(TEXT("Pause preserves fade opacity"), Armor->GetRenderOpacity(), PausedOpacity);
    Armor->UpdateSignalLoss(Armor->SignalLossFadeDuration);
    TestTrue(TEXT("Panel collapses only after fade ends"),
        Armor->IsSignalLossCollapsed());
    TestTrue(TEXT("Outer surface collapses with armor content"),
        Root->GetVisibility() == ESlateVisibility::Collapsed);
    Armor->SetTargetInfoEnabled(true);
    TestTrue(TEXT("Parent show requests cannot revive depleted armor"),
        Armor->GetVisibility() == ESlateVisibility::Collapsed);

    State.CurrentArmor = 10.0f;
    Model->SetArmorData(State);
    TestFalse(TEXT("Regenerated armor returns to its normal update path"),
        Armor->UpdateSignalLoss(0.0f));
    TestFalse(TEXT("Regeneration clears the completed loss state"), Armor->IsSignalLossCollapsed());
    TestTrue(TEXT("Regeneration restores the Designer text color and alpha"),
        Name->GetColorAndOpacity() == OriginalColor);
    TestTrue(TEXT("Regeneration restores the original name"),
        Armor->TextLines.Last().FinalText.EqualTo(State.DisplayName));

    UTerArmorInfoViewModel* Empty = NewObject<UTerArmorInfoViewModel>();
    State.CurrentArmor = 0.0f;
    Empty->Initialize(nullptr, State);
    Armor->SetArmorViewModel(Empty);
    Armor->UpdateSignalLoss(0.0f);
    TestTrue(TEXT("Already destroyed armor is immediately collapsed on acquisition"),
        Armor->IsSignalLossCollapsed());
    return true;
}
#endif
