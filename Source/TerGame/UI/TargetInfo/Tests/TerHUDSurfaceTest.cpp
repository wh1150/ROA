#include "Misc/AutomationTest.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/RetainerBox.h"
#include "Components/NamedSlot.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHUDSurfaceTest, "Ter.UI.TargetInfo.HUDSurface",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHUDSurfaceTest::RunTest(const FString& Parameters)
{
    UTerHUDSurfaceWidget* Surface = NewObject<UTerHUDSurfaceWidget>();
    Surface->Initialize();
    Surface->HUDRetainer = Surface->WidgetTree->ConstructWidget<URetainerBox>(
        URetainerBox::StaticClass(), TEXT("HUDRetainer"));
    Surface->HUDContent = Surface->WidgetTree->ConstructWidget<UNamedSlot>(
        UNamedSlot::StaticClass(), TEXT("HUDContent"));
    Surface->WidgetTree->RootWidget = Surface->HUDRetainer;
    Surface->HUDRetainer->SetContent(Surface->HUDContent);
    UTerArmorInfoWidget* Content = NewObject<UTerArmorInfoWidget>();
    Content->Initialize();
    Surface->EffectMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/UI/Style/Materials/M_HUD_Surface.M_HUD_Surface"));
    Surface->SetContentForSlot(TEXT("HUDContent"), Content);
    // 화면에 배치하지 않는 테스트에서도 Slate 위젯의 수명을 유지한다.
    TSharedRef<SWidget> SlateWidget = Surface->TakeWidget();
    Surface->ApplyEffectSettings();
    URetainerBox* Retainer = Cast<URetainerBox>(Surface->WidgetTree->RootWidget);
    if (!TestNotNull(TEXT("HUD is hosted by a RetainerBox"), Retainer)) return false;
    TestTrue(TEXT("Capture contains original HUD, not a second state machine"),
        Surface->GetHUDContent() == Content);
    TestTrue(TEXT("HUD content resolves through the surface"),
        UTerHUDSurfaceWidget::FindHUDContent(Surface) == Content);
    TestEqual(TEXT("Retainer updates every frame"), Retainer->GetPhaseCount(), 1);
    TestEqual(TEXT("Retainer texture parameter matches material"),
        Retainer->GetTextureParameter(), FName(TEXT("Texture")));
    TestTrue(TEXT("Effect material is connected"),
        Retainer->GetEffectMaterialInterface() == Surface->EffectMaterial);
    UMaterialInstanceDynamic* Material = Retainer->GetEffectMaterial();
    if (!TestNotNull(TEXT("Each surface creates its own dynamic material"), Material)) return false;
    FTerHUDSurfaceSettings Settings;
    Settings.BlurRadius = 7.0f;
    Settings.BlurOpacity = 0.4f;
    Settings.BlurOffset = FVector2D(-2, 4);
    Settings.ChromaticPixels = 1.25f;
    Surface->SetEffectSettings(Settings);
    TestEqual(TEXT("BP blur setting reaches the material"),
        Material->K2_GetScalarParameterValue(TEXT("BlurRadius")), 7.0f);
    TestEqual(TEXT("BP chromatic setting reaches the material"),
        Material->K2_GetScalarParameterValue(TEXT("ChromaticPixels")), 1.25f);
    Settings.BlurOpacity = 2.0f;
    Settings.ChromaticPixels = -1.0f;
    Surface->SetEffectSettings(Settings);
    TestEqual(TEXT("Opacity is clamped"), Surface->EffectSettings.BlurOpacity, 1.0f);
    TestEqual(TEXT("Negative chromatic distance is clamped"),
        Surface->EffectSettings.ChromaticPixels, 0.0f);
    Surface->SetAntiAliasing(true, 0.75f);
    TestEqual(TEXT("BP AA strength reaches the material"),
        Material->K2_GetScalarParameterValue(TEXT("AntiAliasingStrength")), 0.75f);
    Surface->SetAntiAliasing(false, 0.75f);
    TestEqual(TEXT("Disabled AA bypasses the shader filter"),
        Material->K2_GetScalarParameterValue(TEXT("AntiAliasingStrength")), 0.0f);
    Surface->SetAntiAliasing(true, 2.0f);
    TestEqual(TEXT("AA strength is clamped"), Surface->EffectSettings.AntiAliasingStrength, 1.0f);
    Content->RemoveFromParent();
    TestNull(TEXT("Removing content detaches it from the named slot"),
        Surface->HUDContent->GetContent());
    return true;
}
#endif
