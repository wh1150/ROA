#include "STerSugetPoseTile.h"

#include "InputCoreTypes.h"
#include "Styling/AppStyle.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<FTerSugetPoseDrag> FTerSugetPoseDrag::New(FName Name)
{
    TSharedRef<FTerSugetPoseDrag> Drag = MakeShared<FTerSugetPoseDrag>();
    Drag->PoseName = Name;
    Drag->DefaultHoverText = FText::FromName(Name);
    Drag->Construct();
    return Drag;
}

void STerSugetPoseTile::Construct(const FArguments& Args)
{
    PoseName = Args._PoseName;
    OnSelected = Args._OnSelected;
    SBorder::Construct(SBorder::FArguments().Padding(6)
        .BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
        [SNew(STextBlock).Text(FText::FromName(PoseName))]);
    SetToolTipText(FText::FromString(TEXT("클릭: 미리보기 / 드래그: 시간축에 포즈 배치")));
}

FReply STerSugetPoseTile::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    OnSelected.ExecuteIfBound();
    return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply STerSugetPoseTile::OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event)
{
    return FReply::Handled().BeginDragDrop(FTerSugetPoseDrag::New(PoseName));
}
