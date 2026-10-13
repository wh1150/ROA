#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerInventoryScreen.generated.h"

// --- 인벤토리 화면의 메뉴 입력·닫기 동작. 실제 디자인은 자식 WBP에서 구성한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryScreen : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerInventoryScreen(const FObjectInitializer& ObjectInitializer);

protected:
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,
        const FKeyEvent& Event) override;
};
