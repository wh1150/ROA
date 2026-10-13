#include "UI/Foundation/TerHUDSurfaceWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/NamedSlot.h"
#include "Components/RetainerBox.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTerHUDSurfaceWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    ApplyEffectSettings();
}

void UTerHUDSurfaceWidget::SetEffectMaterial(UMaterialInterface* Material)
{
    EffectMaterial = Material;
    ApplyEffectSettings();
}

void UTerHUDSurfaceWidget::SetEffectSettings(FTerHUDSurfaceSettings Settings)
{
    Settings.BlurRadius = FMath::Max(0.0f, Settings.BlurRadius);
    Settings.BlurOpacity = FMath::Clamp(Settings.BlurOpacity, 0.0f, 1.0f);
    Settings.ChromaticPixels = FMath::Max(0.0f, Settings.ChromaticPixels);
    Settings.AntiAliasingStrength = FMath::Clamp(Settings.AntiAliasingStrength, 0.0f, 1.0f);
    EffectSettings = Settings;
    ApplyEffectSettings();
}

void UTerHUDSurfaceWidget::SetEffectEnabled(bool bEnabled)
{
    bEffectEnabled = bEnabled;
    ApplyEffectSettings();
}

void UTerHUDSurfaceWidget::SetBlur(float Radius, float Opacity, FVector2D Offset)
{
    FTerHUDSurfaceSettings Settings = EffectSettings;
    Settings.BlurRadius = Radius;
    Settings.BlurOpacity = Opacity;
    Settings.BlurOffset = Offset;
    SetEffectSettings(Settings);
}

void UTerHUDSurfaceWidget::SetChromaticAberration(float Pixels)
{
    FTerHUDSurfaceSettings Settings = EffectSettings;
    Settings.ChromaticPixels = Pixels;
    SetEffectSettings(Settings);
}

void UTerHUDSurfaceWidget::SetAntiAliasing(bool bEnabled, float Strength)
{
    FTerHUDSurfaceSettings Settings = EffectSettings;
    Settings.bAntiAliasingEnabled = bEnabled;
    Settings.AntiAliasingStrength = Strength;
    SetEffectSettings(Settings);
}

void UTerHUDSurfaceWidget::ApplyEffectSettings()
{
    if (!HUDRetainer) return;
    HUDRetainer->SetTextureParameter(TEXT("Texture"));
    HUDRetainer->SetRenderingPhase(0, 1);
    if (HUDRetainer->GetEffectMaterialInterface() != EffectMaterial)
    {
        HUDRetainer->SetEffectMaterial(EffectMaterial);
    }
    HUDRetainer->SetRetainRendering(bEffectEnabled && EffectMaterial != nullptr);
    // 초기 숨김 상태가 무효화 캐시에 남지 않도록 동적 HUD를 매 프레임 다시 그린다.
    if (UWidget* Content = GetHUDContent()) Content->ForceVolatile(true);
    UMaterialInstanceDynamic* Material = HUDRetainer->GetEffectMaterial();
    if (!Material) return;
    Material->SetScalarParameterValue(TEXT("BlurRadius"), EffectSettings.BlurRadius);
    Material->SetScalarParameterValue(TEXT("BlurOpacity"), EffectSettings.BlurOpacity);
    Material->SetScalarParameterValue(TEXT("BlurOffsetX"), EffectSettings.BlurOffset.X);
    Material->SetScalarParameterValue(TEXT("BlurOffsetY"), EffectSettings.BlurOffset.Y);
    Material->SetScalarParameterValue(TEXT("ChromaticPixels"), EffectSettings.ChromaticPixels);
    Material->SetScalarParameterValue(TEXT("SharpOpacity"), 1.0f);
    Material->SetScalarParameterValue(TEXT("AntiAliasingStrength"),
        EffectSettings.bAntiAliasingEnabled ? EffectSettings.AntiAliasingStrength : 0.0f);
    HUDRetainer->RequestRender();
}

void UTerHUDSurfaceWidget::SetHUDContent(UWidget* Content)
{
    if (Content) Content->ForceVolatile(true);
    SetContentForSlot(TEXT("HUDContent"), Content);
}

UWidget* UTerHUDSurfaceWidget::GetHUDContent() const
{
    return HUDContent ? HUDContent->GetContent() : GetContentForSlot(TEXT("HUDContent"));
}

UUserWidget* UTerHUDSurfaceWidget::FindHUDContent(UUserWidget* HUD)
{
    if (!HUD) return nullptr;
    if (UTerHUDSurfaceWidget* Surface = Cast<UTerHUDSurfaceWidget>(HUD))
    {
        return Cast<UUserWidget>(Surface->GetHUDContent());
    }
    if (!HUD->WidgetTree) return HUD;
    TArray<UWidget*> Widgets;
    HUD->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (UTerHUDSurfaceWidget* Surface = Cast<UTerHUDSurfaceWidget>(Widget))
        {
            return Cast<UUserWidget>(Surface->GetHUDContent());
        }
    }
    return HUD;
}
