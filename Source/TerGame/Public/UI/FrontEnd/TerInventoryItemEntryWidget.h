#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "TerInventoryItemEntryWidget.generated.h"

class UTextBlock;

// --- 목록 항목은 전달받은 ViewModel만 주입한다. 이름 표시와 연출 호출은 BP View Binding이 결정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryItemEntryWidget : public UUserWidget, public IUserObjectListEntry
{
    GENERATED_BODY()

public:
    // --- DisplayName 바인딩 목적지. 같은 원문 재통지는 진행 중인 복호화를 다시 시작하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item")
    void ApplyItemName(const FText& Name);

    // --- 항목 ViewModel의 bEquipped 바인딩 목적지. 실제 장착 성공 상태만 표시한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item")
    void ApplyEquippedState(bool bEquipped);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;

    // --- 현재 행의 목록 선택 상태. 정보창 확정 선택/장착 데이터와 독립적이다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Item")
    bool bEntrySelected = false;

    // --- 장착 표시 상태. 색상 우선순위와 선택 바 디자인은 BP가 결정한다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Item")
    bool bEntryEquipped = false;

    // --- 상태 변경 시 한 번 호출한다. BP에서 색상과 선택 바 가시성을 적용한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Item")
    void RefreshItemStyle();

    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    virtual void NativeOnEntryReleased() override;

    // --- 기존 BP의 이름 텍스트. 배치·폰트·크기는 Designer가 소유한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Item")
    TObjectPtr<UTextBlock> CommonTextBlock_32;

    // --- 목록 항목의 독립 복호화 설정.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory|Text Reveal")
    FTerUITextRevealSettings TextReveal;

private:
    FText DisplayedName;
    bool bHasName = false;
};
