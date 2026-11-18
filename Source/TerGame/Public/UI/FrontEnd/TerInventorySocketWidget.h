#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Misc/Optional.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "Styling/SlateBrush.h"
#include "TerInventorySocketWidget.generated.h"

class UTerInventoryModuleInfoWidget;
class UTerInventoryItemEntryWidget;
class UTextBlock;
class UWidgetAnimation;
class UImage;

// --- Designer에 배치한 Scan Info를 소켓 클릭 시 표시한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventorySocketWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 호스트 전환 중 최신 표시 데이터만 보관하고, 허용된 뒤 정보 연출을 시작한다.
    void SetPresentationEnabled(bool bEnabled);

    // --- 선택 카드에만 미장착 배경을 지정한다. 강조색은 공통 엔트리에서 가져온다.
    void SetCardBackgrounds(const FLinearColor& EquippedBackground, TOptional<FLinearColor> SelectedBackground = {});

    // --- BP View Binding 목적지. 표시 데이터와 선택 연출만 적용하며 게임플레이를 조회하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Socket")
    void ApplyModulePresentation(const FTerInventoryModulePresentation& Presentation);

    // --- 소켓의 최신 모듈 정보. 정보창이 열려 있을 때만 복호화를 다시 실행한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Socket")
    void SetModuleInfo(const FText& Name, const FText& Description, const FText& Stats);

    // --- 이 소켓을 선택한다. 같은 소켓을 다시 요청하면 연출을 재생하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Socket")
    bool ShowModuleInfo();

    // --- 이 소켓의 선택을 해제하고 롤백 연출을 시작한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Socket")
    void HideModuleInfo();

    // --- 새로 선택된 직후 실행한다. BP에서 선택 애니메이션을 연결한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Socket")
    void OnModuleInfoShown();

    // --- 선택 해제 연출. 기본 동작은 정보 카드 전체의 블링크 퇴장이다.
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Socket")
    void OnModuleInfoDeselected();
    virtual void OnModuleInfoDeselected_Implementation();

    // --- 별도 BP 롤백 애니메이션 완료 후 호출한다. 다시 선택된 소켓은 숨기지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Socket")
    void CompleteModuleInfoRollback();

    // --- 인벤토리 패널이 관리하는 현재 선택 상태.
    UFUNCTION(BlueprintPure, Category="Inventory|Socket")
    bool IsSocketSelected() const
    {
        return bSelected;
    }

protected:
    // --- 정보 카드 전체가 블링크 퇴장하는 시간(초). 0이면 즉시 닫힌다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Socket|Dismiss",
        meta=(ClampMin="0", Units="s"))
    float DismissBlinkDuration = 0.24f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Socket|Dismiss",
        meta=(ClampMin="1", ToolTip="정보 카드 퇴장 블링크 횟수"))
    int32 DismissBlinkCount = 3;

    // --- 정보 패널 헤더 복호화. 설명문은 ModuleScanInfo의 독립 설정을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory|Text Reveal")
    FTerUITextRevealSettings TextReveal;

    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry,
        const FPointerEvent& Event) override;

    // --- ModuleScanInfo 또는 기존 WBP_InventoryModuleScanInfoWidget 이름으로 배치한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Socket")
    TObjectPtr<UTerInventoryModuleInfoWidget> ModuleScanInfo;

    // --- 선택 전에도 표시할 모듈 이름. 기존 CommonTextBlock_32 이름도 지원한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Socket")
    TObjectPtr<UTextBlock> ModuleNameText;

    // --- 이름 오른쪽의 일반·세트 표시다.
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> ModuleGrade;

    // --- 목록과 같은 아이템 아이콘을 표시하는 기존 헤더 Image다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Socket", meta=(BindWidgetOptional))
    TObjectPtr<UImage> SocketIcon;

private:
    void RefreshCardColors();
    void ApplyModuleIcon(TSoftObjectPtr<UTexture2D> Icon);
    void ResetModuleIcon();
    void SetSelected(bool bNewSelected);
    void BeginPresentationDismissal();
    void FinishPresentationDismissal();

    // --- 기존 BP 진입 연출에서 사용하는 애니메이션 이름을 유지한다.
    UPROPERTY(BlueprintReadOnly, Transient, Category="Inventory|Socket",
        meta=(BindWidgetAnimOptional, AllowPrivateAccess="true"))
    TObjectPtr<UWidgetAnimation> WGA_Selected;

    bool bSelected = false;
    bool bPresentationEnabled = true;
    bool bHasPendingPresentation = false;
    bool bDismissingPresentation = false;
    bool bHasPresented = false;
    float DismissElapsed = 0.0f;
    FTerInventoryModulePresentation PendingPresentation;

    UPROPERTY(Transient)
    TObjectPtr<UTerInventoryItemEntryWidget> ModuleHeader;

    UPROPERTY(Transient)
    TObjectPtr<class UBorder> InfoGridBorder;
    FLinearColor DefaultInfoGridTint = FLinearColor::White;

    TOptional<FLinearColor> EquippedCardBackground;
    TOptional<FLinearColor> SelectedCardBackground;
    TOptional<FLinearColor> AppliedCardAccent;
    TSoftObjectPtr<UTexture2D> DisplayedModuleIcon;

    UPROPERTY(Transient)
    FSlateBrush DefaultModuleIconBrush;

    FText ModuleName;
    FText ModuleDescription;
    FText ModuleStats;
};
