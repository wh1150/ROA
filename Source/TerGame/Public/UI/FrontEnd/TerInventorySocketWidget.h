#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "TerInventorySocketWidget.generated.h"

class UTerInventoryModuleInfoWidget;
class UTextBlock;
class UWidgetAnimation;

// --- Designer에 배치한 Scan Info를 소켓 클릭 시 표시한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventorySocketWidget : public UUserWidget
{
    GENERATED_BODY()

public:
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

    // --- 선택 해제 연출. 기본 동작은 WGA_Selected 역재생이며 BP에서 교체할 수 있다.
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
    // --- 정보 패널 헤더 복호화. 설명문은 ModuleScanInfo의 독립 설정을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory|Text Reveal")
    FTerUITextRevealSettings TextReveal;

    virtual void NativeOnInitialized() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry,
        const FPointerEvent& Event) override;

    // --- ModuleScanInfo 또는 기존 WBP_InventoryModuleScanInfoWidget 이름으로 배치한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Socket")
    TObjectPtr<UTerInventoryModuleInfoWidget> ModuleScanInfo;

    // --- 선택 전에도 표시할 모듈 이름. 기존 CommonTextBlock_32 이름도 지원한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Socket")
    TObjectPtr<UTextBlock> ModuleNameText;

private:
    void SetSelected(bool bNewSelected);

    UFUNCTION()
    void HandleSelectionAnimationFinished();

    // --- 기존 선택 연출을 기본 롤백에서 역재생한다. 배치된 BP 애니메이션 이름을 유지한다.
    UPROPERTY(BlueprintReadOnly, Transient, Category="Inventory|Socket",
        meta=(BindWidgetAnimOptional, AllowPrivateAccess="true"))
    TObjectPtr<UWidgetAnimation> WGA_Selected;

    bool bSelected = false;
    bool bDefaultRollbackPlaying = false;
    FText ModuleName;
    FText ModuleDescription;
    FText ModuleStats;
};
