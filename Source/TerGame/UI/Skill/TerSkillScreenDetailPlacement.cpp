#include "UI/Skill/TerSkillScreenWidget.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "UI/Skill/TerSkillNodeWidget.h"
#include "UI/Skill/TerSkillTreeWidget.h"

// --- 상세 패널의 관련 노드 회피 및 위치 적용 -----------------------------
FVector2D UTerSkillScreenWidget::FindDetailFollowPosition(const FGeometry& LayerGeometry, const FVector2D& PanelSize,
    const FVector2D& NodeMin, const FVector2D& NodeMax)
{
    const FVector2D LayerSize = LayerGeometry.GetLocalSize();
    const FVector2D Min = LayerGeometry.AbsoluteToLocal(NodeMin);
    const FVector2D Max = LayerGeometry.AbsoluteToLocal(NodeMax);
    const double Margin = DetailScreenMargin;
    const double MaxX = FMath::Max(Margin, LayerSize.X - Margin - PanelSize.X);
    const double MaxY = FMath::Max(Margin, LayerSize.Y - Margin - PanelSize.Y);
    const double Y = FMath::Clamp(0.5 * (Min.Y + Max.Y) - PanelSize.Y * DetailVerticalAnchor, Margin, MaxY);
    const double RightX = Max.X + DetailNodeGap;
    const double LeftX = Min.X - DetailNodeGap - PanelSize.X;
    const FVector2D Left(FMath::Clamp(LeftX, Margin, MaxX), Y);
    const FVector2D Right(FMath::Clamp(RightX, Margin, MaxX), Y);
    if (!bDetailAvoidRelatedSkills)
    {
        const bool bRightFits = RightX + PanelSize.X <= LayerSize.X - Margin;
        const bool bLeftFits = LeftX >= Margin;
        return (bDetailPreferRight ? (bRightFits || !bLeftFits) : (!bLeftFits && bRightFits)) ? Right : Left;
    }
    const FVector2D Scores = SkillTree->GetDetailPanelOcclusion(LayerGeometry,
        FBox2D(Left, Left + PanelSize), FBox2D(Right, Right + PanelSize), FMath::Max(DetailAvoidancePadding, 0.0f),
        FMath::Max(DetailRelatedWeight, 0.0f), FMath::Max(DetailSelectedWeight, 1.0f), FMath::Max(DetailProximityWeight, 0.0f));
    if (DetailSideNode.Get() != SkillTree->GetSelectedNode())
    {
        DetailSideNode = SkillTree->GetSelectedNode();
        bDetailOnRight = FMath::IsNearlyEqual(Scores.X, Scores.Y) ? bDetailPreferRight : Scores.Y < Scores.X;
    }
    else if (bDetailOnRight && Scores.X + DetailSideSwitchThreshold < Scores.Y)
    {
        bDetailOnRight = false;
    }
    else if (!bDetailOnRight && Scores.Y + DetailSideSwitchThreshold < Scores.X)
    {
        bDetailOnRight = true;
    }
    return bDetailOnRight ? Right : Left;
}

void UTerSkillScreenWidget::UpdateDetailPlacement()
{
    if (!DetailBox || !SkillTree)
    {
        return;
    }
    // --- 설명창은 Focus 상태에서만 보인다(Idle 전체 보기에서는 숨긴다).
    FVector2D NodeMin, NodeMax;
    const bool bHasNode = SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus
        && SkillTree->GetSelectedNodeAbsoluteRect(NodeMin, NodeMax);
    // --- 표시·숨김은 애니메이션을 거친다. 숨기는 중에도 위치는 마지막 값을 유지한다.
    SetDetailShown(bHasNode);
    if (!bHasNode)
    {
        return;
    }
    const FVector2D PanelSize = DetailBox->GetDesiredSize();
    const double Margin = DetailScreenMargin;
    // --- 실제 WBP의 Overlay 구성에서도 Follow Node를 적용한다. Canvas 슬롯은 필요하지 않다.
    if (DetailPlacement == ETerSkillDetailPlacement::FollowNode && SkillDetailOverlay && SkillDetailOverlay->GetParent())
    {
        const FGeometry& ViewGeometry = SkillDetailOverlay->GetParent()->GetCachedGeometry();
        if (ViewGeometry.GetLocalSize().X <= 0.0f || PanelSize.X <= 0.0 || PanelSize.Y <= 0.0)
        {
            return;
        }
        const FVector2D Target = FindDetailFollowPosition(ViewGeometry, PanelSize, NodeMin, NodeMax);
        const FSlateLayoutTransform ToView = Inverse(ViewGeometry.GetAccumulatedLayoutTransform());
        const FVector2D BoxRest = FVector2D(ToView.TransformPoint(DetailBox->GetCachedGeometry().GetAccumulatedLayoutTransform().GetTranslation()));
        const FVector2D Translation = Target - BoxRest;
        if (!Translation.Equals(LastDetailPosition, 0.5f))
        {
            LastDetailPosition = Translation;
            SkillDetailOverlay->SetRenderTranslation(Translation);
        }
        return;
    }
    if (DetailPlacement == ETerSkillDetailPlacement::NodeOffset)
    {
        const UTerSkillNodeWidget* Node = SkillTree->GetSelectedNode();
        const UWidget* Viewport = SkillDetailOverlay ? SkillDetailOverlay->GetParent() : nullptr;
        if (!Node || !Viewport)
        {
            return;
        }
        const FGeometry& ViewGeometry = Viewport->GetCachedGeometry();
        const FVector2D ViewSize = ViewGeometry.GetLocalSize();
        if (ViewSize.X <= 0.0)
        {
            return;
        }
        // --- 노드 중심 + 노드의 Detail Offset에 설명창 왼쪽 위를 두고, ViewportOverlay 여백 안으로 밀어 넣는다.
        const FVector2D NodeCenter = ViewGeometry.AbsoluteToLocal(0.5 * (NodeMin + NodeMax));
        const FVector2D Wanted = NodeCenter + Node->DetailOffset;
        const FVector2D Target(
            FMath::Clamp(Wanted.X, Margin, FMath::Max(Margin, ViewSize.X - Margin - PanelSize.X)),
            FMath::Clamp(Wanted.Y, Margin, FMath::Max(Margin, ViewSize.Y - Margin - PanelSize.Y)));
        // --- 레이아웃 변환은 렌더 이동을 빼고 계산되므로, 이동 전 DetailBox 자리를 기준으로 이동량을 구한다.
        const FSlateLayoutTransform ToView = Inverse(ViewGeometry.GetAccumulatedLayoutTransform());
        const FVector2D BoxRest = FVector2D(ToView.TransformPoint(DetailBox->GetCachedGeometry().GetAccumulatedLayoutTransform().GetTranslation()));
        const FVector2D Translation = Target - BoxRest;
        // --- 렌더 이동만 바꾸므로 레이아웃을 다시 계산하지 않는다. 바뀐 프레임에만 갱신한다.
        if (!Translation.Equals(LastDetailPosition, 0.5f))
        {
            LastDetailPosition = Translation;
            SkillDetailOverlay->SetRenderTranslation(Translation);
        }
        return;
    }
    UCanvasPanelSlot* DetailSlot = Cast<UCanvasPanelSlot>(DetailBox->Slot);
    const UWidget* Layer = DetailBox->GetParent();
    if (!DetailSlot || !Layer)
    {
        return;
    }
    const FGeometry& LayerGeometry = Layer->GetCachedGeometry();
    const FVector2D LayerSize = LayerGeometry.GetLocalSize();
    if (LayerSize.X <= 0.0)
    {
        return;
    }
    if (DetailPlacement == ETerSkillDetailPlacement::Docked)
    {
        // --- 화면 한쪽 고정: 화면의 Anchor 지점에 패널의 같은 비율 지점을 맞추고 여백 안으로 자른다.
        const FVector2D Docked = LayerSize * DetailDockAnchor - PanelSize * DetailDockAnchor;
        const FVector2D DockedPosition(
            FMath::Clamp(Docked.X, Margin, FMath::Max(Margin, LayerSize.X - Margin - PanelSize.X)),
            FMath::Clamp(Docked.Y, Margin, FMath::Max(Margin, LayerSize.Y - Margin - PanelSize.Y)));
        if (!DockedPosition.Equals(LastDetailPosition, 0.5f))
        {
            LastDetailPosition = DockedPosition;
            DetailSlot->SetAutoSize(true);
            DetailSlot->SetPosition(DockedPosition);
        }
        return;
    }
    const FVector2D Position = FindDetailFollowPosition(LayerGeometry, PanelSize, NodeMin, NodeMax);
    // --- 위치가 바뀐 프레임에만 슬롯을 갱신해 레이아웃 무효화를 줄인다.
    if (!Position.Equals(LastDetailPosition, 0.5f))
    {
        LastDetailPosition = Position;
        DetailSlot->SetAutoSize(true);
        DetailSlot->SetPosition(Position);
    }
}

