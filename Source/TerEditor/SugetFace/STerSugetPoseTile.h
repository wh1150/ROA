#pragma once

#include "CoreMinimal.h"
#include "Widgets/Layout/SBorder.h"
#include "DragAndDrop/DecoratedDragDropOp.h"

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
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
    FName PoseName;
    FSimpleDelegate OnSelected;
};
