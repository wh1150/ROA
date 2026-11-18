#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerInventoryModuleSocketListWidget.generated.h"

class UListView;
class USizeBox;

// --- 모듈 호버·도킹에 쓰는 소켓 목록 WBP. 모든 모듈이 같은 WBP를 배치해 재사용한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryModuleSocketListWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UListView* GetListView() const;

    // --- 목록 영역 크기(Slate 단위). 0인 축은 내용 크기를 따른다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module List|Layout")
    FVector2D ListSize = FVector2D(320.0f, 80.0f);

    // --- 모듈을 선택했을 때 이 목록이 위치·크기를 맞출 Overview 목록 위젯 이름. 대상은 투명한 자리로만 쓰인다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module List|Module", meta=(GetOptions="GetLayoutWidgetNames"))
    FName OverviewTarget;

protected:
    virtual void NativePreConstruct() override;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UListView> SocketList;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> ListBounds;

private:
    UFUNCTION()
    TArray<FString> GetLayoutWidgetNames() const;
};

namespace TerInventoryModulePlacement
{
    // --- Widget을 자기 레이아웃 자리에서 Target 위젯의 위치·크기로 Progress만큼 보간해 렌더 변환으로 적용한다.
    // --- 레이아웃이 계산되지 않았으면 false를 반환한다.
    bool PlaceToTarget(UWidget& Widget, const UWidget* Target, float Progress);

    // --- 크기 0인 축은 덮어쓰기를 해제한다.
    void ApplySize(USizeBox* Box, const FVector2D& Size);

    // --- GetOptions용. 위젯이 놓인 Widget Blueprint의 위젯 이름 목록.
    TArray<FString> GetOwnerWidgetNames(const UWidget& Widget);
}
