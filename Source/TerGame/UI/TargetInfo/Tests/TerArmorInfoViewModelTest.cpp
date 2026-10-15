#include "Misc/AutomationTest.h"
#include "Boss/TerBossArmorComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"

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
#endif
