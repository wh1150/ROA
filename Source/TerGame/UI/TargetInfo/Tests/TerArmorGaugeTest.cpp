#include "Misc/AutomationTest.h"
#include "Boss/TerBossArmorComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerArmorGaugeTest, "Ter.UI.TargetInfo.TEST.ArmorGauge",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerArmorGaugeTest::RunTest(const FString& Parameters)
{
    UTerArmorInfoViewModel* Model = NewObject<UTerArmorInfoViewModel>();
    FBossArmorEntryState State;
    State.EntryId = TEXT("TEST_ArmorGauge");
    State.CurrentArmor = State.MaxArmor = 500;
    Model->Initialize(nullptr, State);
    TestEqual(TEXT("500 armor creates five 100-point cells"), Model->GaugeCellCount, 5);
    TestEqual(TEXT("Full rightmost cell"), Model->GetGaugeCellFillRatio(4), 1.0f);
    State.CurrentArmor = 450;
    Model->SetArmorData(State);
    TestEqual(TEXT("Damage preserves maximum cell count"), Model->GaugeCellCount, 5);
    TestEqual(TEXT("Four full cells remain"), Model->GetGaugeCellFillRatio(3), 1.0f);
    TestEqual(TEXT("Rightmost cell is half full"), Model->GetGaugeCellFillRatio(4), 0.5f);
    State.CurrentArmor = 350;
    Model->SetArmorData(State);
    TestEqual(TEXT("Fourth cell is partially filled"), Model->GetGaugeCellFillRatio(3), 0.5f);
    TestEqual(TEXT("Fifth cell is fully hidden"), Model->GetGaugeCellFillRatio(4), 0.0f);
    State.CurrentArmor = State.MaxArmor = 550;
    Model->SetArmorData(State);
    TestEqual(TEXT("Partial maximum uses a sixth cell"), Model->GaugeCellCount, 6);
    TestEqual(TEXT("Partial maximum retains its actual capacity"), Model->GetGaugeCellFillRatio(5), 0.5f);
    Model->SetArmorPerCell(50);
    TestEqual(TEXT("Designer unit changes rebuild required count"), Model->GaugeCellCount, 11);
    TestEqual(TEXT("Smaller unit fills the last cell"), Model->GetGaugeCellFillRatio(10), 1.0f);
    Model->SetArmorPerCell(100);
    TestEqual(TEXT("Out-of-range indices are empty"), Model->GetGaugeCellFillRatio(99), 0.0f);
    TestEqual(TEXT("Negative indices are empty"), Model->GetGaugeCellFillRatio(-1), 0.0f);

    UTerArmorInfoWidget* Widget = NewObject<UTerArmorInfoWidget>();
    Widget->SetArmorViewModel(Model);
    for (int32 Index = 0; Index < Model->GaugeCellCount; ++Index)
    {
        FTerArmorGaugeVisual& Visual = Widget->GaugeVisuals.AddDefaulted_GetRef();
        Visual.Widget = NewObject<UTerHUDSurfaceWidget>(Widget);
    }
    TestEqual(TEXT("Initial cells receive their ratios"), Widget->RefreshGaugeFill(), 6);
    TestEqual(TEXT("Unchanged gauge performs no BP material updates"), Widget->RefreshGaugeFill(), 0);
    const UUserWidget* LastWidget = Widget->GaugeVisuals.Last().Widget;
    State.CurrentArmor = 525;
    Model->SetArmorData(State);
    TestEqual(TEXT("CurrentArmor field notification updates the rightmost ratio"),
        Widget->GaugeVisuals.Last().FillRatio, 0.25f);
    TestTrue(TEXT("Damage reuses the same cell widget"), Widget->GaugeVisuals.Last().Widget == LastWidget);
    TestEqual(TEXT("Notification leaves no duplicate pending update"), Widget->RefreshGaugeFill(), 0);
    State.CurrentArmor = 0;
    Model->SetArmorData(State);
    TestTrue(TEXT("Depleted gauge still drives Signal Loss"), Model->bDepleted);
    TestEqual(TEXT("Empty gauge keeps capacity cells"), Model->GaugeCellCount, 6);
    State.MaxArmor = 0;
    Model->SetArmorData(State);
    TestEqual(TEXT("Zero capacity has no cells"), Model->GaugeCellCount, 0);

    // 저장된 실제 WBP를 생성해 MVVM 변경이 BP의 GetDynamicMaterial/FillRatio까지 전달되는지 검사한다.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    UClass* LayoutClass = LoadClass<UTerArmorInfoWidget>(nullptr,
        TEXT("/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoLayout.WBP_ArmorInfoLayout_C"));
    UTerArmorInfoWidget* Layout = LayoutClass ? CreateWidget<UTerArmorInfoWidget>(World, LayoutClass) : nullptr;
    if (TestNotNull(TEXT("Actual armor layout loads"), Layout))
    {
        const TSharedRef<SWidget> Slate = Layout->TakeWidget();
        State.CurrentArmor = State.MaxArmor = 500;
        Model->SetArmorData(State);
        Layout->SetArmorViewModel(Model);
        if (TestEqual(TEXT("Actual vertical layout creates five BP entries"), Layout->GaugeVisuals.Num(), 5))
        {
            UUserWidget* Entry = Layout->GaugeVisuals.Last().Widget;
            UImage* Image = Cast<UImage>(Entry->GetWidgetFromName(TEXT("ShieldImage")));
            UMaterialInstanceDynamic* MID = Image
                ? Cast<UMaterialInstanceDynamic>(Image->GetBrush().GetResourceObject()) : nullptr;
            if (TestNotNull(TEXT("BP creates the icon dynamic material"), MID))
            {
                TestEqual(TEXT("Full icon material fill"), MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 1.0f);
                State.CurrentArmor = 450;
                Model->SetArmorData(State);
                TestEqual(TEXT("450 armor reaches the rightmost BP MID as 0.5"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.5f);
                TestTrue(TEXT("Actual damage does not recreate the entry"), Layout->GaugeVisuals.Last().Widget == Entry);
                TestTrue(TEXT("Actual damage reuses the same MID"), Image->GetBrush().GetResourceObject() == MID);
            }
            TestTrue(TEXT("Existing horizontal layout switch is preserved"), Layout->SetCompactLayout(true));
            TestEqual(TEXT("Horizontal layout also has five entries"), Layout->GaugeVisuals.Num(), 5);
            UImage* HorizontalImage = Cast<UImage>(
                Layout->GaugeVisuals.Last().Widget->GetWidgetFromName(TEXT("ShieldImage")));
            UMaterialInstanceDynamic* HorizontalMID = HorizontalImage
                ? Cast<UMaterialInstanceDynamic>(HorizontalImage->GetBrush().GetResourceObject()) : nullptr;
            if (TestNotNull(TEXT("Horizontal layout also uses BP dynamic material"), HorizontalMID))
            {
                TestEqual(TEXT("Layout switch retains partial fill"),
                    HorizontalMID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.5f);
            }
        }
    }
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
