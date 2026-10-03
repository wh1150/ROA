#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoViewModel.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerArmorShieldTest, "Ter.UI.TargetInfo.ArmorShields",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerArmorShieldTest::RunTest(const FString& Parameters)
{
    UTerTargetInfoComponent* Component = NewObject<UTerTargetInfoComponent>();
    FTerTargetArmorBinding Armor;
    Armor.DisplayName = FText::FromString(TEXT("Arm"));
    Armor.Shields = { { ETerArmorShieldType::WeakShield, 3 },
        { ETerArmorShieldType::HardShield, 1 }, { ETerArmorShieldType::SkillShield, 2 } };
    Component->SetArmorList({ Armor });
    UTerArmorInfoViewModel* Model = NewObject<UTerArmorInfoViewModel>();
    Model->SetArmorData(&Component->ArmorBindings[0]);
    TestEqual(TEXT("Six icons"), Model->Shields.Num(), 6);
    TestTrue(TEXT("Skill first"), Model->Shields[0]->ArmorType == ETerArmorShieldType::SkillShield);
    TestTrue(TEXT("Hard middle"), Model->Shields[2]->ArmorType == ETerArmorShieldType::HardShield);
    TestTrue(TEXT("Weak last"), Model->Shields[5]->ArmorType == ETerArmorShieldType::WeakShield);
    TestTrue(TEXT("Hard color matches sRGB AC1521"), Model->Shields[2]->ShieldColor.Equals(
        FLinearColor::FromSRGBColor(FColor(172, 21, 33, 255))));
    Component->SetArmorShieldValue(0, ETerArmorShieldType::SkillShield, 1);
    Component->SetArmorShieldValue(0, ETerArmorShieldType::HardShield, 0);
    Model->SetArmorData(&Component->ArmorBindings[0]);
    TestTrue(TEXT("Skill reduction breaks its icon"), Model->Shields[1]->bBroken);
    TestTrue(TEXT("Hard reduction breaks its icon"), Model->Shields[2]->bBroken);
    Model->SetArmorData(&Component->ArmorBindings[0]);
    TestEqual(TEXT("Repeated sync retains six during break"), Model->Shields.Num(), 6);
    Model->AdvanceDissolve(0.1f, 0.2f);
    TestEqual(TEXT("Half dissolve"), Model->Shields[1]->DissolveAmount, 0.5f);
    Model->AdvanceDissolve(0.1f, 0.2f);
    TestEqual(TEXT("Completed breaks removed"), Model->Shields.Num(), 4);
    Component->SetArmorShieldValue(0, ETerArmorShieldType::HardShield, 2);
    Model->SetArmorData(&Component->ArmorBindings[0]);
    TestEqual(TEXT("Restored shields appear"), Model->Shields.Num(), 6);
    TestTrue(TEXT("Hard order restored"), Model->Shields[1]->ArmorType == ETerArmorShieldType::HardShield);
    Component->SetArmorShieldValue(0, ETerArmorShieldType::WeakShield, -1);
    Model->SetArmorData(&Component->ArmorBindings[0]);
    Model->AdvanceDissolve(0.0f, 0.0f);
    TestEqual(TEXT("Negative count clamps, zero duration removes"), Model->Shields.Num(), 3);
    TestFalse(TEXT("Invalid armor index"), Component->SetArmorShieldValue(
        2, ETerArmorShieldType::HardShield, 1));
    Model->SetArmorData(nullptr);
    TestEqual(TEXT("Clear removes all icons"), Model->Shields.Num(), 0);
    return true;
}

#endif
