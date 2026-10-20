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
    FBossArmorEntryState State;
    State.EntryId = TEXT("Head");
    State.DisplayName = FText::FromString(TEXT("Head"));
    State.SpecialArmor = 1;
    State.WeakArmor = 2;

    UTerArmorInfoViewModel* Model = NewObject<UTerArmorInfoViewModel>();
    Model->Initialize(nullptr, State);
    if (!TestEqual(TEXT("Icons follow entry counts"), Model->Shields.Num(), 3))
    {
        return false;
    }
    TestTrue(TEXT("Skill icon comes first"), Model->Shields[0]->ArmorType == ETerArmorShieldType::SkillShield);
    TestTrue(TEXT("Shield colors are assigned"), Model->Shields[0]->ShieldColor != FLinearColor::White);

    // 깨진 아이콘만 디졸브가 끝나면 제거된다.
    Model->Shields[1]->BreakShield();
    Model->AdvanceDissolve(0.5f, 1.0f);
    TestEqual(TEXT("Half dissolve keeps the icon"), Model->Shields.Num(), 3);
    Model->AdvanceDissolve(0.5f, 1.0f);
    TestEqual(TEXT("Finished dissolve removes the icon"), Model->Shields.Num(), 2);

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
    State.WeakArmor = 2;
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

    State.WeakArmor = 1;
    Model->SetArmorData(State);
    TestFalse(TEXT("One remaining shield does not lose signal"), Armor->UpdateSignalLoss(0.0f));
    State.WeakArmor = 0;
    Model->SetArmorData(State);
    TestTrue(TEXT("Depletion ignores broken icons still dissolving"), Model->bDepleted);
    TestEqual(TEXT("Broken visuals can remain during signal loss"), Model->Shields.Num(), 2);
    TestTrue(TEXT("Signal loss replaces normal armor updates"), Armor->UpdateSignalLoss(0.0f));
    TestTrue(TEXT("Signal loss starts red during decryption"),
        Name->GetColorAndOpacity() == FSlateColor(FLinearColor::Red));
    Armor->SignalLossColor = FLinearColor(0.9f, 0.2f, 0.1f, 1.0f);
    TestTrue(TEXT("The existing name line displays signal-loss typography"),
        Armor->TextLines.Last().FinalText.EqualTo(Armor->SignalLossText));
    Armor->UpdateSignalLoss(0.1f);
    TestTrue(TEXT("BP color changes apply without restarting signal loss"),
        Name->GetColorAndOpacity() == FSlateColor(Armor->SignalLossColor));
    Armor->HandleModelChanged(Model, {});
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
    TestTrue(TEXT("Panel collapses after decryption plus one second"),
        Armor->IsSignalLossCollapsed());
    TestTrue(TEXT("Outer surface collapses with armor content"),
        Root->GetVisibility() == ESlateVisibility::Collapsed);
    Armor->SetTargetInfoEnabled(true);
    TestTrue(TEXT("Parent show requests cannot revive depleted armor"),
        Armor->GetVisibility() == ESlateVisibility::Collapsed);

    State.WeakArmor = 1;
    Model->SetArmorData(State);
    TestFalse(TEXT("Regenerated armor returns to its normal update path"),
        Armor->UpdateSignalLoss(0.0f));
    TestFalse(TEXT("Regeneration clears the completed loss state"), Armor->IsSignalLossCollapsed());
    TestTrue(TEXT("Regeneration restores the Designer text color and alpha"),
        Name->GetColorAndOpacity() == OriginalColor);
    TestTrue(TEXT("Regeneration restores the original name"),
        Armor->TextLines.Last().FinalText.EqualTo(State.DisplayName));

    UTerArmorInfoViewModel* Empty = NewObject<UTerArmorInfoViewModel>();
    State.WeakArmor = 0;
    Empty->Initialize(nullptr, State);
    Armor->SetArmorViewModel(Empty);
    Armor->UpdateSignalLoss(0.0f);
    TestTrue(TEXT("Already destroyed armor is immediately collapsed on acquisition"),
        Armor->IsSignalLossCollapsed());
    return true;
}
#endif
