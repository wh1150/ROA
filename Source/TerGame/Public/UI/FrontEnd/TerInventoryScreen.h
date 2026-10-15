#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerInventoryScreen.generated.h"

// --- 공통 인벤토리 화면의 메뉴 입력·닫기 동작. 몸체 표시는 플레이어 패널이 담당한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryScreen : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerInventoryScreen(const FObjectInitializer& ObjectInitializer);

    // --- 상세/컬렉션 Back의 분기는 스크린 BP가 소유한다. 미구현 BP의 기본 동작은 메뉴 종료다.
    UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="Inventory|Navigation")
    void RequestInventoryBack();
    virtual void RequestInventoryBack_Implementation();

protected:
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,
        const FKeyEvent& Event) override;
};
