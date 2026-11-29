#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "TerArmorInfoWidget.generated.h"

class UTerArmorInfoViewModel;
class UTerArmorShieldViewModel;
class UDynamicEntryBox;
class UImage;
class UTexture2D;
class UCurveFloat;
class UProgressBar;
class UTerTargetInfoGaugeWidget;

UENUM(BlueprintType)
enum class ETerArmorGaugeDisplay : uint8
{
    Icons,
    ProgressBar
};

USTRUCT()
struct FTerArmorShieldVisual
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UTerArmorShieldViewModel> Model;

    UPROPERTY(Transient)
    TObjectPtr<UImage> Image;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;
};

// --- 칸 위젯과 마지막 표시 비율만 보관한다. 브러시·MID·레이아웃은 BP가 소유한다.
USTRUCT()
struct FTerArmorGaugeVisual
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UUserWidget> Widget;

    float FillRatio = -1.0f;
};

// --- 장갑 전용 View. 배치·마커·리드라인은 기존 TargetInfo HUD를 재사용한다.
UCLASS(Blueprintable)
class TERGAME_API UTerArmorInfoWidget : public UTerTargetInfoWidget
{
    GENERATED_BODY()

public:
    UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer);

    // --- 아이콘 칸 또는 전체 아머 비율 게이지를 선택한다. 레이아웃과 스타일은 BP가 소유한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetGaugeDisplay,
        Category = "Target Info|Armor|Gauge")
    ETerArmorGaugeDisplay GaugeDisplay = ETerArmorGaugeDisplay::Icons;

    UFUNCTION(BlueprintCallable, Category = "Target Info|Armor|Gauge")
    void SetGaugeDisplay(ETerArmorGaugeDisplay Display);

    // --- BP: 한 아이콘의 아머 수치. 100이면 최대 아머 500을 5칸으로 표시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Gauge",
        meta = (ClampMin = "1"))
    float ArmorPerCell = 100.0f;

    // --- 부위 마커 ㄱ자의 상하좌우 여백(px). 양수는 바깥, 음수는 안쪽. 점·배경에는 적용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Marker")
    FMargin CornerLinePadding = FMargin(0.0f);

    // --- 렌더박스 크기 대비 ㄱ자 안쪽 여백. 0.1=해당 축의 10%, 음수는 바깥. 픽셀 패딩과 합산한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Marker",
        meta = (UIMin = "0", UIMax = "0.5"))
    FMargin CornerLineInsetRatio = FMargin(0.0f);

    // --- 현재 표시량에서 새 아머 수치까지 보간하는 시간(초). 0이면 즉시 반영한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Gauge|Animation",
        meta = (ClampMin = "0", Units = "s"))
    float GaugeFillDuration = 0.2f;

    // --- X=정규화 시간, Y=진행도(0~1). 비우면 선형이며 월드 정지 시 보간도 멈춘다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Gauge|Animation")
    TObjectPtr<UCurveFloat> GaugeFillCurve;

    // --- 새 칸 생성 또는 비율 변경 시 호출한다. BP에서 아이콘 MID의 FillRatio를 설정한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Target Info|Armor|Gauge")
    void ApplyArmorGaugeCell(UUserWidget* CellWidget, float FillRatio);

    // --- 속성 --------------------------------------------------------------------------------------
    // --- BP: 깨지지 않은 쉴드의 흰색/알파 마스크 이미지입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield")
    TObjectPtr<UTexture2D> IntactShieldImage;

    // --- BP: 깨진 쉴드의 흰색/알파 마스크 이미지입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield")
    TObjectPtr<UTexture2D> BrokenShieldImage;

    // --- BP: UI 머티리얼의 ShieldTexture / ShieldColor / DissolveAmount 파라미터를 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield")
    TObjectPtr<UMaterialInterface> ShieldMaterial;

    // --- BP: 쉴드가 깨진 뒤 디졸브하여 사라지는 시간입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Shield",
        meta = (ClampMin = "0", Units = "s"))
    float ShieldDissolveDuration = 0.25f;

    // --- 해당 아머의 모든 쉴드가 파괴됐을 때 기존 이름 자리에 복호화하여 표시할 문구.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss")
    FText SignalLossText = NSLOCTEXT("TerArmorInfo", "SignalLoss", "Signal Loss");

    // --- 복호화 중부터 유지 시간이 끝날 때까지 사용할 문구 색상. 기본 빨강, 복구 시 원래 색상으로 돌아간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss")
    FLinearColor SignalLossColor = FLinearColor::Red;

    // --- Signal Loss 문구의 복호화 시간(초). 기존 생성·복원 블링크 설정을 함께 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss",
        meta = (ClampMin = "0", Units = "s"))
    float SignalLossRevealDuration = 0.35f;

    // --- 문구의 복호화·블링크가 끝난 뒤 페이드아웃 전까지 유지할 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss",
        meta = (ClampMin = "0", Units = "s"))
    float SignalLossHoldDuration = 1.0f;

    // --- 통합 아머의 본 옆 파괴 안내가 사라지기 직전에 재생하는 블링크.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss",
        meta = (ClampMin = "0", Units = "s"))
    float SignalLossExitBlinkDuration = 0.24f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss",
        meta = (ClampMin = "1"))
    int32 SignalLossExitBlinkCount = 2;

    // --- 유지 시간이 끝난 뒤 페이드아웃하는 시간(초). 0이면 즉시 Collapse한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Signal Loss",
        meta = (ClampMin = "0", Units = "s"))
    float SignalLossFadeDuration = 0.2f;

    // --- 완료된 파괴 안내는 부모의 일반 표시 갱신으로 다시 활성화하지 않는다.
    UFUNCTION(BlueprintPure, Category = "Target Info|Armor|Signal Loss")
    bool IsSignalLossCollapsed() const { return bSignalLossCollapsed; }

    // --- BP: WeakShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor WeakShieldColor = FLinearColor::FromSRGBColor(FColor(56, 183, 248, 255));

    // --- BP: HardShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor HardShieldColor = FLinearColor::FromSRGBColor(FColor(172, 21, 33, 255));

    // --- BP: SkillShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor SkillShieldColor = FLinearColor::FromSRGBColor(FColor(160, 0, 248, 255));

    // --- BP: FieldNotify로 이름·현재/최대 아머·칸 수를 제공하는 MVVM 모델입니다.
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|ViewModel")
    TObjectPtr<UTerArmorInfoViewModel> ViewModel;

    // --- BP에서 Manual ViewModel 소스를 교체한다. C++은 View Binding을 생성하지 않는다.
    UFUNCTION(BlueprintImplementableEvent, Category="Target Info|Armor|ViewModel")
    void OnArmorViewModelChanged(UTerArmorInfoViewModel* Model);

    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorDisplayName(FText Text);

    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorValueText(FText Text);

    // --- 표시량 보간만 수행한다. 호출 시점과 데이터 필드는 BP View Binding에서 정한다.
    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorGaugeValue(float Value);

    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorGaugeMaximum(float Value);

    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorGaugeCellCount(int32 Count);

    UFUNCTION(BlueprintCallable, Category="Target Info|Armor|Bindings")
    void SetArmorGaugeUnit(float Value);

    // --- 아이콘 Image에 쉴드 데이터·머티리얼 갱신을 연결한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Armor|Bindings")
    void BindShieldImage(UTerArmorShieldViewModel* Model, UImage* Image);

protected:
    // --- 함수 --------------------------------------------------------------------------------------
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual void HandleInfoChanged() override;
    virtual float GetTextRevealDuration(bool bScanInfo = false) const override;

    // --- 속성 --------------------------------------------------------------------------------------
    // --- Designer의 아머 행 WBP. 내부 이름 ArmorName·ArmorGauge·ShieldEntries·ArmorInfo(선택)를 찾는다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Armor|Bindings")
    TObjectPtr<UUserWidget> ArmorEntry;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|Bindings")
    TObjectPtr<UTextBlock> ArmorName;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|Bindings")
    TObjectPtr<UDynamicEntryBox> ShieldEntries;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|Bindings")
    TObjectPtr<UTerTargetInfoGaugeWidget> ArmorGauge;

private:
    friend class UTerTargetInfoWidget;
    friend class FTerArmorSignalLossTest;
    friend class FTerTargetTextRevealTest;
    friend class FTerArmorGaugeTest;

    // --- 부모 HUD의 월드 시간으로 갱신한다. true이면 일반 마커·배치 갱신을 생략한다.
    bool UpdateSignalLoss(float DeltaTime);
    void CollapseSignalLoss();
    void RestoreSignalLossColor();

    // --- 현재 ArmorVM의 FieldNotify 구독을 안전하게 교체하고 표시를 즉시 갱신한다.
    void SetArmorViewModel(UTerArmorInfoViewModel* NewViewModel);
    // --- ViewModel의 FieldNotify 변경만 구독한다.
    void HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field);
    void RefreshShieldImage(FTerArmorShieldVisual& Visual);
    void ClearShieldBindings();
    // --- ArmorEntry 안의 이름·게이지·쉴드 목록을 한 번만 찾는다.
    void BindArmorEntry();
    class UTerGlitchBreakBox* GetGaugeBreakBox() const;
    // --- 칸 수 변경 시에만 엔트리를 만들고, 피해 시에는 비율만 갱신한다.
    void RebuildGaugeWidgets();
    int32 RefreshGaugeFill();
    void UpdateGaugeTransition(float DeltaTime);
    void UpdateGaugeVisibility();
    void RefreshGaugeWidth();

    float DisplayedArmor = -1.0f;
    float GaugeStartArmor = 0.0f;
    float GaugeTargetArmor = 0.0f;
    float GaugeTransitionElapsed = -1.0f;

    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(Transient)
    TArray<FTerArmorShieldVisual> ShieldVisuals;

    UPROPERTY(Transient)
    TArray<FTerArmorGaugeVisual> GaugeVisuals;

    // --- 아머 행의 선택적 "현재 / 최대" 텍스트. 없으면 수치 텍스트를 생략한다.
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ArmorInfo;

    // --- 아머 파괴 표시 상태 -----------------------------
    float SignalLossElapsed = -1.0f;
    bool bSignalLossCollapsed = false;
    TWeakObjectPtr<UTextBlock> SignalLossColorTarget;
    FSlateColor SignalLossOriginalColor;
    TOptional<ESlateVisibility> SignalLossValueVisibility;
};
