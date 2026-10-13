#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerHUDSurfaceWidget.generated.h"

class URetainerBox;
class UNamedSlot;
class UMaterialInterface;

// --- Designer 및 BP에서 조절하는 HUD 효과. 거리는 캡처 텍스처 픽셀 기준이다.
USTRUCT(BlueprintType)
struct FTerHUDSurfaceSettings
{
    GENERATED_BODY()

    // --- 블러 반경(px). 0이면 반경 없이 뒷면만 합성한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blur", meta = (ClampMin = "0"))
    float BlurRadius = 3.0f;

    // --- 흐린 뒷면의 불투명도. 0이면 블러 뒷면을 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blur",
        meta = (ClampMin = "0", ClampMax = "1"))
    float BlurOpacity = 0.12f;

    // --- 뒷면 이동량(px). 양수 X는 오른쪽, 양수 Y는 아래쪽이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blur")
    FVector2D BlurOffset = FVector2D(1.5, 2.0);

    // --- 가로 RGB 분리 거리(px). 0이면 색수차를 끈다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chromatic Aberration",
        meta = (ClampMin = "0"))
    float ChromaticPixels = 0.65f;

    // --- 캡처한 HUD의 색·알파 가장자리에 후처리 AA를 적용한다. 내부 UI에만 적용된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Anti Aliasing")
    bool bAntiAliasingEnabled = true;

    // --- AA 혼합 강도. 0은 원본, 1은 전체 적용. 작은 글자가 흐리면 낮춘다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Anti Aliasing",
        meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bAntiAliasingEnabled"))
    float AntiAliasingStrength = 0.5f;
};

// --- 공통 WBP_HUDSurface의 HUDContent 슬롯에 내용 위젯을 탑재한다.
UCLASS()
class TERGAME_API UTerHUDSurfaceWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- Texture 매개변수로 캡처 화면을 받는 UI/AlphaComposite 머티리얼.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetEffectMaterial,
        Category = "HUD|Effect")
    TObjectPtr<UMaterialInterface> EffectMaterial;

    // --- Designer에서 즉시 미리 보고 BP에서 Set Effect Settings로 런타임 값을 변경한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetEffectSettings,
        Category = "HUD|Effect")
    FTerHUDSurfaceSettings EffectSettings;

    // --- false이면 Retainer 효과를 우회하고 원본 위젯을 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetEffectEnabled,
        Category = "HUD|Effect")
    bool bEffectEnabled = true;

    UFUNCTION(BlueprintSetter, Category = "HUD|Effect")
    void SetEffectMaterial(UMaterialInterface* Material);

    UFUNCTION(BlueprintSetter, Category = "HUD|Effect")
    void SetEffectSettings(FTerHUDSurfaceSettings Settings);

    UFUNCTION(BlueprintSetter, Category = "HUD|Effect")
    void SetEffectEnabled(bool bEnabled);

    // --- BP에서 블러 반경·불투명도·뒷면 이동을 함께 변경한다.
    UFUNCTION(BlueprintCallable, Category = "HUD|Effect")
    void SetBlur(float Radius, float Opacity, FVector2D Offset);

    // --- BP에서 색수차 거리(px)를 변경한다. 0이면 끈다.
    UFUNCTION(BlueprintCallable, Category = "HUD|Effect")
    void SetChromaticAberration(float Pixels);

    // --- BP에서 HUD AA를 켜고 강도(0~1)를 조절한다. false 또는 0이면 AA를 우회한다.
    UFUNCTION(BlueprintCallable, Category = "HUD|Effect")
    void SetAntiAliasing(bool bEnabled, float Strength = 0.5f);

    // --- 속성을 직접 바꾼 뒤 적용할 때 사용한다. Designer 미리보기에서도 자동 호출된다.
    UFUNCTION(BlueprintCallable, Category = "HUD|Effect")
    void ApplyEffectSettings();

    // --- Designer 슬롯 배치를 그대로 사용하며, BP에서도 내용 위젯을 교체할 수 있다.
    UFUNCTION(BlueprintCallable, Category = "HUD|Content")
    void SetHUDContent(UWidget* Content);

    // --- HUDContent에 배치된 원본 내용 위젯.
    UFUNCTION(BlueprintPure, Category = "HUD|Content")
    UWidget* GetHUDContent() const;

    // --- 효과 위젯을 포함한 HUD WBP에서 게임 로직을 담당하는 내용 위젯을 찾는다.
    UFUNCTION(BlueprintPure, Category = "HUD|Content")
    static UUserWidget* FindHUDContent(UUserWidget* HUD);

protected:
    virtual void NativePreConstruct() override;

private:
    friend class FTerHUDSurfaceTest;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<URetainerBox> HUDRetainer;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UNamedSlot> HUDContent;
};
