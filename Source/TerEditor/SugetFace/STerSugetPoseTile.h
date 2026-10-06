#pragma once

#include "CoreMinimal.h"
#include "Widgets/Layout/SBorder.h"
#include "DragAndDrop/DecoratedDragDropOp.h"

// --- 타임라인 드롭에 전달할 포즈 이름. 라이브러리 배열의 주소를 보관하지 않는다.
class FTerSugetPoseDrag final : public FDecoratedDragDropOp
{
  public:
    DRAG_DROP_OPERATOR_TYPE(FTerSugetPoseDrag, FDecoratedDragDropOp)
    static TSharedRef<FTerSugetPoseDrag> New(FName Name);
    FName PoseName;
};

// --- 포즈 목록의 항목. 클릭 선택과 타임라인으로 드래그하는 동작을 함께 제공한다.
class STerSugetPoseTile final : public SBorder
{
  public:
    SLATE_BEGIN_ARGS(STerSugetPoseTile) {}
    SLATE_ARGUMENT(FName, PoseName)
    SLATE_EVENT(FSimpleDelegate, OnSelected)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    virtual FReply OnMouseButtonDown(
        const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event) override;

  private:
    // --- 항목의 식별 이름과 클릭 선택 통지. 드래그는 같은 이름을 별도 전달한다.
    FName PoseName;
    FSimpleDelegate OnSelected;
};
