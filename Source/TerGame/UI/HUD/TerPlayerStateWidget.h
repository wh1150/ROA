#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerPlayerStateWidget.generated.h"

class UImage;
class UMaterialInstanceDynamic;

// --- BP는 Image·레이아웃·MVVM 연결을 구성하고 C++은 리소스 게이지 연출만 갱신한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerPlayerStateWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerPlayerStateWidget(const FObjectInitializer& ObjectInitializer);

    // --- 재생 쉴드 증감 보간 시간(초). 0이면 즉시 반영한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Shield", meta = (ClampMin = "0", Units = "s"))
    float ShieldGaugeBlendDuration = 0.2f;

    // --- 쉴드 한 칸의 최대량. 최대 쉴드 / 단위의 내림값을 SegmentCount로 전달한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Shield", meta = (ClampMin = "0.01"))
    float ShieldUnitsPerSegment = 10.0f;

    // --- 대쉬 충전·소모 보간 시간(초). 0이면 즉시 반영한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Dash", meta = (ClampMin = "0", Units = "s"))
    float DashGaugeBlendDuration = 0.08f;

    // --- 대쉬 사용 가능/불가 시 채도·밝기 전환 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Dash", meta = (ClampMin = "0", Units = "s"))
    float DashAvailabilityBlendDuration = 0.12f;

    // --- 대쉬 불가 시 탈색 비율. 0은 원래 색, 1은 흑백이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Dash", meta = (ClampMin = "0", ClampMax = "1"))
    float DashUnavailableDesaturation = 0.5f;

    // --- 대쉬 불가 시 밝기 배율. 사용 가능 시 1로 복원한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player HUD|Dash", meta = (ClampMin = "0"))
    float DashUnavailableBrightnessScale = 0.7f;

    UFUNCTION(BlueprintCallable, Category = "Player HUD|Bindings")
    void SetShieldGaugePercent(float Value);

    UFUNCTION(BlueprintCallable, Category = "Player HUD|Bindings")
    void SetShieldGaugeMaximum(float Value);

    UFUNCTION(BlueprintCallable, Category = "Player HUD|Bindings")
    void SetDashGaugePercent(float Value);

    UFUNCTION(BlueprintCallable, Category = "Player HUD|Bindings")
    void SetDashGaugeMaximum(int32 Value);

    UFUNCTION(BlueprintCallable, Category = "Player HUD|Bindings")
    void SetDashAvailability(bool bAvailable);

    // --- BP에서 Image 브러시를 런타임 교체한 뒤 호출하여 MID를 새 브러시에 다시 연결한다.
    UFUNCTION(BlueprintCallable, Category = "Player HUD|Materials")
    void RefreshGaugeMaterials();

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Player HUD|Widgets")
    TObjectPtr<UImage> Image_shield;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Player HUD|Widgets")
    TObjectPtr<UImage> Image_dash;

private:
    friend class FTerPlayerResourceGaugeTest;

    struct FScalarBlend
    {
        float Current = 0.0f;
        float Target = 0.0f;
        float Start = 0.0f;
        float Elapsed = 0.0f;

        void SetTarget(float Value);
        bool Update(float DeltaTime, float Duration);
    };

    void ApplyDashColor() const;
    static void SetMaterialScalar(UMaterialInstanceDynamic* Material, FName Name, float Value);

    FScalarBlend ShieldFill;
    FScalarBlend DashFill;
    FScalarBlend DashDim;
    float ShieldMaximum = 0.0f;
    int32 DashMaximum = 0;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> ShieldMaterial;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DashMaterial;
};
