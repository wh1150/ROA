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

    // --- Designer에 배치된 가로/세로 패널을 전환한다. 위젯 부모나 슬롯은 변경하지 않는다.
    bool SetCompactLayout(bool bCompact);

    // --- Designer에 미리 배치한 가로·세로 WBP를 연결한다. 크기·슬롯·부모는 변경하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Armor|Bindings")
    void BindArmorLayouts(UUserWidget* Vertical, UUserWidget* Horizontal);

    // --- BP에서 생성한 아이콘 Image에 쉴드 데이터·머티리얼 갱신을 연결한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Armor|Bindings")
    void BindShieldImage(UTerArmorShieldViewModel* Model, UImage* Image);

protected:
    // --- BP에서 Designer의 가로·세로 WBP를 BindArmorLayouts에 전달한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Target Info|Armor|Bindings")
    void InitializeArmorLayouts();

    // --- 엔트리 생성·리셋은 BP에서 처리하고 각 Image를 BindShieldImage로 등록한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Target Info|Armor|Bindings")
    void RebuildShieldWidgets(UDynamicEntryBox* Entries,
        const TArray<UTerArmorShieldViewModel*>& Shields);

    // --- 함수 --------------------------------------------------------------------------------------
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
    TObjectPtr<UDynamicEntryBox> ShieldEntries;

    // --- BindArmorLayouts가 연결한 가로 WBP. 내부 이름은 ArmorName/ShieldEntries다.
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|Bindings")
    TObjectPtr<UUserWidget> HorizontalLayout;

private:
    friend class UTerTargetInfoWidget;
    friend class FTerTargetArmorDockingTest;

    // --- 현재 ArmorVM의 FieldNotify 구독을 안전하게 교체하고 표시를 즉시 갱신한다.
    void SetArmorViewModel(UTerArmorInfoViewModel* NewViewModel);
    // --- ViewModel의 FieldNotify 변경만 구독한다.
    void HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field);
    void RebuildShieldImages();
    void RefreshShieldImage(FTerArmorShieldVisual& Visual);
    void ClearShieldBindings();

    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(Transient)
    TArray<FTerArmorShieldVisual> ShieldVisuals;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> VerticalInfoPanel;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> VerticalArmorName;

    UPROPERTY(Transient)
    TObjectPtr<UDynamicEntryBox> VerticalShieldEntries;

    // --- 최초 BP 연결 시 찾은 가로 자식. 전환할 때 위젯 트리를 다시 검색하지 않는다.
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> HorizontalArmorName;

    UPROPERTY(Transient)
    TObjectPtr<UDynamicEntryBox> HorizontalShieldEntries;

    bool bViewModelDelegatesBound = false;
    bool bHorizontalLayoutActive = false;
};
