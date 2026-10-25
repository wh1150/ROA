#include "Misc/AutomationTest.h"
#include "Boss/TerBossArmorComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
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
    Widget->GaugeFillDuration = 0.0f;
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
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    TestEqual(TEXT("CurrentArmor field notification updates the rightmost ratio"),
        Widget->GaugeVisuals.Last().FillRatio, 0.25f);
    TestTrue(TEXT("Damage reuses the same cell widget"), Widget->GaugeVisuals.Last().Widget == LastWidget);
    TestEqual(TEXT("Notification leaves no duplicate pending update"), Widget->RefreshGaugeFill(), 0);
    State.CurrentArmor = 0;
    Model->SetArmorData(State);
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    TestTrue(TEXT("Depleted gauge still drives Signal Loss"), Model->bDepleted);
    TestEqual(TEXT("Empty gauge keeps capacity cells"), Model->GaugeCellCount, 6);
    State.MaxArmor = 0;
    Model->SetArmorData(State);
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    TestEqual(TEXT("Zero capacity has no cells"), Model->GaugeCellCount, 0);

    UProgressBar* VerticalBar = NewObject<UProgressBar>(Widget);
    UProgressBar* HorizontalBar = NewObject<UProgressBar>(Widget);
    Widget->BindArmorProgressBars(VerticalBar, VerticalBar, HorizontalBar, HorizontalBar);
    Widget->SetGaugeDisplay(ETerArmorGaugeDisplay::ProgressBar);
    State.MaxArmor = 1000;
    State.CurrentArmor = 500;
    Model->SetArmorData(State);
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    TestEqual(TEXT("Progress bar displays normalized armor"), VerticalBar->GetPercent(), 0.5f);
    TestEqual(TEXT("Progress mode creates no icon entries"), Widget->GaugeVisuals.Num(), 0);
    TestEqual(TEXT("Unchanged progress performs no setter"), Widget->RefreshGaugeFill(), 0);
    Widget->bHorizontalLayoutActive = true;
    Widget->RefreshGaugeFill();
    TestEqual(TEXT("Horizontal progress preserves displayed amount"), HorizontalBar->GetPercent(), 0.5f);
    State.MaxArmor = 2000;
    Model->SetArmorData(State);
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    TestEqual(TEXT("Maximum-only change updates normalized fill"), HorizontalBar->GetPercent(), 0.25f);
    Widget->GaugeFillDuration = 1.0f;
    State.CurrentArmor = 0;
    Model->SetArmorData(State);
    Widget->SetArmorGaugeValue(Model->CurrentArmor);
    Widget->SetArmorGaugeMaximum(Model->MaxArmor);
    Widget->UpdateGaugeTransition(0.0f);
    TestEqual(TEXT("Zero world delta preserves progress"), HorizontalBar->GetPercent(), 0.25f);
    Widget->UpdateGaugeTransition(0.5f);
    TestEqual(TEXT("Progress bar reuses armor interpolation"), HorizontalBar->GetPercent(), 0.125f);
    Widget->UpdateGaugeTransition(0.5f);
    TestEqual(TEXT("Progress finishes at zero"), HorizontalBar->GetPercent(), 0.0f);
    Widget->SetGaugeDisplay(ETerArmorGaugeDisplay::Icons);
    TestTrue(TEXT("Progress container collapses in icon mode"),
        HorizontalBar->GetVisibility() == ESlateVisibility::Collapsed);

    // 저장된 실제 WBP를 생성해 MVVM 변경이 BP의 GetDynamicMaterial/FillRatio까지 전달되는지 검사한다.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    UClass* LayoutClass = LoadClass<UTerArmorInfoWidget>(nullptr,
        TEXT("/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoLayout.WBP_ArmorInfoLayout_C"));
    UTerArmorInfoWidget* Layout = LayoutClass ? CreateWidget<UTerArmorInfoWidget>(World, LayoutClass) : nullptr;
    if (TestNotNull(TEXT("Actual armor layout loads"), Layout))
    {
        const TSharedRef<SWidget> Slate = Layout->TakeWidget();
        // 디자이너가 WBP에 설정한 커브와 무관하게 이 검사는 선형 보간의 중간값을 확인한다.
        Layout->GaugeFillCurve = nullptr;
        Layout->ArmorPerCell = 100.0f;
        Layout->SetGaugeDisplay(ETerArmorGaugeDisplay::Icons);
        // 실제 보스 컴포넌트의 초기 스냅샷과 피해 델리게이트가 BP MID까지 이어져야 한다.
        AActor* Boss = World->SpawnActor<AActor>();
        UBossArmorComponent* Armor = NewObject<UBossArmorComponent>(Boss);
        FBossArmorEntryDefinition Definition;
        Definition.EntryId = TEXT("TEST_GaugeBody");
        Definition.MaxArmor = 300.0f;
        Armor->ArmorEntries = { Definition };
        Armor->RestoreArmor();
        UTerTargetInfoViewModel* Target = NewObject<UTerTargetInfoViewModel>();
        Target->Initialize(Boss, Armor, FText::FromString(TEXT("TEST_Boss")), {});
        if (!TestEqual(TEXT("Actual boss source supplies one armor model"), Target->ArmorViewModels.Num(), 1))
        {
            GEngine->DestroyWorldContext(World);
            World->DestroyWorld(false);
            return false;
        }
        Model = Target->ArmorViewModels[0];
        Layout->SetArmorViewModel(Model);
        if (TestEqual(TEXT("300 boss armor creates three BP entries"), Layout->GaugeVisuals.Num(), 3))
        {
            UUserWidget* Entry = Layout->GaugeVisuals.Last().Widget;
            UImage* Image = Cast<UImage>(Entry->GetWidgetFromName(TEXT("ShieldImage")));
            UMaterialInstanceDynamic* MID = Image
                ? Cast<UMaterialInstanceDynamic>(Image->GetBrush().GetResourceObject()) : nullptr;
            if (TestNotNull(TEXT("BP creates the icon dynamic material"), MID))
            {
                TArray<FMaterialParameterInfo> Parameters;
                TArray<FGuid> ParameterIds;
                MID->GetAllScalarParameterInfo(Parameters, ParameterIds);
                TestTrue(TEXT("Authored material actually declares FillRatio"),
                    Parameters.Contains(FMaterialParameterInfo(TEXT("FillRatio"))));
                TestEqual(TEXT("Full icon material fill"), MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 1.0f);
                Armor->ResolveArmorHit(nullptr, 50.0f);
                TestEqual(TEXT("Actual boss damage reaches the VM"), Model->CurrentArmor, 250.0f);
                TestEqual(TEXT("Damage starts from current displayed fill"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 1.0f);
                Layout->UpdateGaugeTransition(0.0f);
                TestEqual(TEXT("Zero world delta does not advance fill"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 1.0f);
                Layout->UpdateGaugeTransition(Layout->GaugeFillDuration * 0.5f);
                TestEqual(TEXT("Halfway damage leaves 75 percent of the last cell"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.75f);
                Layout->UpdateGaugeTransition(Layout->GaugeFillDuration * 0.5f);
                TestEqual(TEXT("250 armor reaches the rightmost BP MID as 0.5"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.5f);
                TestTrue(TEXT("Actual damage does not recreate the entry"), Layout->GaugeVisuals.Last().Widget == Entry);
                TestTrue(TEXT("Actual damage reuses the same MID"), Image->GetBrush().GetResourceObject() == MID);
                Armor->RestoreArmor();
                Armor->ResolveArmorHit(nullptr, 22.0f);
                Layout->UpdateGaugeTransition(Layout->GaugeFillDuration);
                TestEqual(TEXT("278 armor leaves 78 percent of the last cell"),
                    MID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.78f);
                TestEqual(TEXT("Completed transition performs no unchanged BP writes"),
                    Layout->RefreshGaugeFill(), 0);
            }
            TestTrue(TEXT("Existing horizontal layout switch is preserved"), Layout->SetCompactLayout(true));
            TestEqual(TEXT("Horizontal layout also has three entries"), Layout->GaugeVisuals.Num(), 3);
            UImage* HorizontalImage = Cast<UImage>(
                Layout->GaugeVisuals.Last().Widget->GetWidgetFromName(TEXT("ShieldImage")));
            UMaterialInstanceDynamic* HorizontalMID = HorizontalImage
                ? Cast<UMaterialInstanceDynamic>(HorizontalImage->GetBrush().GetResourceObject()) : nullptr;
            if (TestNotNull(TEXT("Horizontal layout also uses BP dynamic material"), HorizontalMID))
            {
                TestEqual(TEXT("Layout switch retains partial fill"),
                    HorizontalMID->K2_GetScalarParameterValue(TEXT("FillRatio")), 0.78f);
            }
        }
    }
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
