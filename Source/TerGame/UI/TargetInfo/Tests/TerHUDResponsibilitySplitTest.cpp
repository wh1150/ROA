#include "Misc/AutomationTest.h"
#include "UI/HUD/TerPlayerStateWidget.h"
#include "UI/TargetInfo/TerTargetCornerScanWidget.h"
#include "Materials/Material.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Curves/CurveFloat.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerResourceGaugeTest, "Ter.UI.HUD.TEST.ResourceGaugeBlend",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerResourceGaugeTest::RunTest(const FString& Parameters)
{
    UWidgetBlueprintGeneratedClass* WidgetClass = LoadObject<UWidgetBlueprintGeneratedClass>(nullptr,
        TEXT("/Game/Ter/UI/Hud/MainHUD/WBP_PlayerStateWidget.WBP_PlayerStateWidget_C"));
    if (!TestNotNull(TEXT("Player HUD BP exists"), WidgetClass)) return false;
    TestTrue(TEXT("Player HUD uses the native gauge class"),
        WidgetClass->IsChildOf(UTerPlayerStateWidget::StaticClass()));
    TestTrue(TEXT("Removing BP Tick preserves native animation ticking"),
        WidgetClass->ClassRequiresNativeTick());
    UTerPlayerStateWidget::FScalarBlend Blend;
    Blend.SetTarget(1.0f);
    TestTrue(TEXT("Active gauge updates"), Blend.Update(0.1f, 0.2f));
    TestEqual(TEXT("Gauge is halfway at half duration"), Blend.Current, 0.5f);
    Blend.SetTarget(0.25f);
    TestEqual(TEXT("Retarget starts at current display"), Blend.Start, 0.5f);
    Blend.Update(0.1f, 0.2f);
    TestEqual(TEXT("Retarget interpolates without resetting to origin"), Blend.Current, 0.375f);
    Blend.SetTarget(0.25f);
    TestEqual(TEXT("Repeated snapshot does not restart elapsed time"), Blend.Elapsed, 0.1f);
    Blend.Update(0.1f, 0.2f);
    TestEqual(TEXT("Completion reaches exact target"), Blend.Current, 0.25f);
    TestFalse(TEXT("Completed gauge stops emitting updates"), Blend.Update(1.0f, 0.2f));
    Blend.SetTarget(2.0f);
    Blend.Update(0.0f, 0.0f);
    TestEqual(TEXT("Zero duration and clamping are supported"), Blend.Current, 1.0f);
    Blend.SetTarget(0.0f);
    Blend.Update(0.0f, 1.0f);
    TestEqual(TEXT("Paused time preserves current output"), Blend.Current, 1.0f);

    UCurveFloat* Curve = NewObject<UCurveFloat>(GetTransientPackage(), TEXT("TEST_DashDimCurve"));
    Curve->FloatCurve.AddKey(0.0f, 0.0f);
    Curve->FloatCurve.AddKey(0.5f, 0.25f);
    Curve->FloatCurve.AddKey(1.0f, 1.0f);
    UTerPlayerStateWidget::FScalarBlend Dim;
    Dim.SetTarget(1.0f);
    Dim.Update(0.5f, 1.0f, Curve);
    TestEqual(TEXT("Color curve changes dimming speed"), Dim.Current, 0.25f);
    Dim.SetTarget(0.0f);
    Dim.Update(0.5f, 1.0f, Curve);
    TestEqual(TEXT("Restoration starts from current curved output"), Dim.Current, 0.1875f);
    Dim.Update(0.5f, 1.0f, Curve);
    TestEqual(TEXT("Curved restoration reaches exact original color"), Dim.Current, 0.0f);
    TestFalse(TEXT("Finished color stops updating"), Dim.Update(1.0f, 1.0f, Curve));
    Dim.SetTarget(1.0f);
    TestFalse(TEXT("Paused color does not emit unchanged output"), Dim.Update(0.0f, 1.0f, Curve));
    Dim.Update(0.0f, 0.0f, Curve);
    TestEqual(TEXT("Zero duration bypasses color curve"), Dim.Current, 1.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCornerBackgroundBPTest, "Ter.UI.HUD.TEST.CornerBackgroundFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCornerBackgroundBPTest::RunTest(const FString& Parameters)
{
    UTerTargetCornerScanWidget* Marker = NewObject<UTerTargetCornerScanWidget>();
    UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), TEXT("TEST_BPBackground"));
    Marker->SetBackgroundMaterial(Material);
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000.0, 800.0),
        FSlateLayoutTransform(1.0f));
    Marker->SetMarkerState(Geometry, FBox2D(FVector2D(100.0, 200.0), FVector2D(300.0, 400.0)),
        FTerTargetCornerScanSettings(), 0.0f, 1.0f, 0.5f, 1.0f, FLinearColor::White, true,
        FMargin(0.0f));
    TestTrue(TEXT("BP receives a calculated background frame"), Marker->bBackgroundFrameValid);
    TestEqual(TEXT("BP receives background convergence size"), Marker->LastBackgroundSize,
        FVector2D(100.0, 100.0));
    TestEqual(TEXT("BP receives the same expansion alpha"), Marker->LastBackgroundColor.A, 0.5f);
    Marker->SetBackgroundMaterial(nullptr);
    TestEqual(TEXT("Clearing material hides the BP image"), Marker->LastBackgroundColor.A, 0.0f);
    return true;
}
#endif
