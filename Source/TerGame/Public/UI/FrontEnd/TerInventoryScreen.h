#pragma once

#include "CoreMinimal.h"
#include "Camera/TerCameraComponent.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerInventoryScreen.generated.h"

class UTerInventoryPlayerWidget;

// --- 공통 인벤토리 화면의 메뉴 입력·닫기 동작. 몸체 표시는 플레이어 패널이 담당한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryScreen : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerInventoryScreen(const FObjectInitializer& ObjectInitializer);

    // --- 활성화 중 사용할 카메라 모드. 비우면 현재 카메라를 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera")
    TSubclassOf<UTerCameraMode> InventoryCameraMode;

    // --- 기본 전신 카메라 프로필. 소켓 상세에서 빈 태그로 복귀할 때도 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag InventoryCameraProfile;

    // --- 열린 화면의 카메라 요청만 변경한다. 빈 태그는 기본 전신 프로필로 복귀한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Camera")
    bool SetInventoryCameraProfile(FGameplayTag ProfileTag);

    // --- 상세 화면에서는 전신샷으로 복귀하고 전신샷에서는 메뉴를 닫는다.
    UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="Inventory|Navigation")
    void RequestInventoryBack();
    virtual void RequestInventoryBack_Implementation();

protected:
    // --- Designer가 구성한 플레이어 패널. 다른 인벤토리 화면에서는 생략할 수 있다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTerInventoryPlayerWidget> PlayerPanel;

    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,
        const FKeyEvent& Event) override;
private:
    void ReleaseInventoryCamera();
    TWeakObjectPtr<UTerCameraComponent> InventoryCamera;
    FTerCameraRequestHandle InventoryCameraRequest;
};
