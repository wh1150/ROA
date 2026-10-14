#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "TerArmorInfoWidget.generated.h"

class UTerArmorInfoViewModel;
class UTerArmorShieldViewModel;
class UCommonTextStyle;
class UHorizontalBox;
class UImage;
class UTexture2D;
class UVerticalBoxSlot;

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

// --- 장갑 전용 View. 배치·마커·리드라인은 기존 TargetInfo HUD를 재사용한다.
UCLASS(Blueprintable)
class TERGAME_API UTerArmorInfoWidget : public UTerTargetInfoWidget
{
    GENERATED_BODY()

public:
    UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer);

    // --- 체력바 아래 한 줄 배치에서 이름과 쉴드 사이의 간격(px).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Docking",
        meta = (ClampMin = "0", EditCondition = "ArmorEndMode == ETerArmorInfoEndMode::DockBelowHealth", EditConditionHides))
    float CompactNameGap = 8.0f;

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

    // --- BP: 개별 쉴드 아이콘의 크기입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield")
    FVector2D ShieldIconSize = FVector2D(32.0);

    // --- BP: 쉴드 아이콘 사이의 간격입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield",
        meta = (ClampMin = "0"))
    float ShieldIconGap = 4.0f;

    // --- BP: WeakShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor WeakShieldColor = FLinearColor::FromSRGBColor(FColor(56, 183, 248, 255));

    // --- BP: HardShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor HardShieldColor = FLinearColor::FromSRGBColor(FColor(172, 21, 33, 255));

    // --- BP: SkillShield 아이콘과 UI 머티리얼에 적용할 색상입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor|Shield|Colors")
    FLinearColor SkillShieldColor = FLinearColor::FromSRGBColor(FColor(160, 0, 248, 255));

    // --- BP: FieldNotify로 이름·쉴드 목록·아이콘 상태를 제공하는 MVVM 모델입니다.
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|ViewModel")
    TObjectPtr<UTerArmorInfoViewModel> ViewModel;

    // --- 기존 이름·쉴드를 한 줄로 재배치하거나 Designer의 원래 순서·슬롯 설정으로 복원한다.
    bool SetCompactLayout(bool bCompact);

protected:
    // --- 함수 --------------------------------------------------------------------------------------
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual void HandleInfoChanged() override;

    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional),
        Category = "Target Info|Armor|Bindings")
    TObjectPtr<UTextBlock> ArmorName;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional),
        Category = "Target Info|Armor|Bindings")
    TObjectPtr<UHorizontalBox> ShieldRow;

private:
    friend class UTerTargetInfoWidget;
    friend class FTerTargetArmorDockingTest;
    // --- 현재 ArmorVM의 FieldNotify 구독을 안전하게 교체하고 표시를 즉시 갱신한다.
    void SetArmorViewModel(UTerArmorInfoViewModel* NewViewModel);
    bool bViewModelDelegatesBound = false;
    // --- HUD 상태·ViewModel은 유지하고 지정한 WBP의 정보 패널만 교체한다.
    bool SetDesignedLayout(bool bHorizontal);
    const UTerArmorInfoWidget* GetShieldAppearance() const;
    // --- ViewModel의 FieldNotify 변경만 구독한다.
    void HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field);
    void RebuildShieldImages();
    void RefreshShieldImage(FTerArmorShieldVisual& Visual);
    void ClearShieldBindings();

    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(Transient)
    TArray<FTerArmorShieldVisual> ShieldVisuals;

    UPROPERTY(Transient)
    TObjectPtr<UHorizontalBox> CompactRow;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UWidget>> OriginalArmorChildren;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UVerticalBoxSlot>> OriginalArmorSlots;

    UPROPERTY(Transient)
    TSubclassOf<UTerArmorInfoWidget> HorizontalLayoutClass;
    UPROPERTY()
    TSubclassOf<UCommonTextStyle> ArmorNameTextStyle;
    UPROPERTY(Transient)
    TObjectPtr<UTerArmorInfoWidget> HorizontalLayout;
    UPROPERTY(Transient)
    TObjectPtr<UWidget> VerticalInfoPanel;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> VerticalArmorName;
    UPROPERTY(Transient)
    TObjectPtr<UHorizontalBox> VerticalShieldRow;
    bool bHorizontalLayoutActive = false;
};
