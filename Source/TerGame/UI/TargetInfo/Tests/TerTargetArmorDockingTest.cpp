#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"
#include "Blueprint/WidgetTree.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/DynamicEntryBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Spacer.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Curves/CurveFloat.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCombinedArmorTextDockingTest,
    "Ter.UI.TargetInfo.CombinedArmorTextDocking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCombinedArmorTextDockingTest::RunTest(const FString& Parameters)
{
    UTerTargetInfoWidget* Parent = NewObject<UTerArmorInfoWidget>();
    Parent->InfoPanel = NewObject<UVerticalBox>(Parent);
    UTerTargetInfoProfile* Profile = NewObject<UTerTargetInfoProfile>(Parent);
    Profile->ScanSequence.ArmorPlacement = ETerTargetInfoArmorPlacement::Combined;
    Parent->ActiveTargetProfile = Profile;

    UTerTargetInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = Parent;
    Armor->InfoPanel = NewObject<UVerticalBox>(Armor);
    UTextBlock* DetachedText = NewObject<UTextBlock>(Armor);
    FTerTargetTextLine& Line = Armor->TextLines.AddDefaulted_GetRef();
    Line.Widget = DetachedText;

    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000, 800), FSlateLayoutTransform());
    for (int32 Repeat = 0; Repeat < 3; ++Repeat)
    {
        Armor->ArmorDockPhase = UTerTargetInfoWidget::EArmorDockPhase::Moving;
        Armor->InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
        DetachedText->SetRenderOpacity(1.0f);
        Line.PaintAlpha = 1.0f;

        TestTrue(TEXT("Combined armor uses dock placement"), Armor->UpdateArmorDockPlacement(Geometry, 10.0f));
        TestFalse(TEXT("Combined armor hides the part panel"), Armor->InfoPanel->IsVisible());
        TestEqual(TEXT("Detached armor value no longer paints through Slate"), DetachedText->GetRenderOpacity(), 0.0f);
        TestEqual(TEXT("Detached armor value no longer paints as glyphs"), Line.PaintAlpha, 0.0f);
    }
    return true;
}
#endif
