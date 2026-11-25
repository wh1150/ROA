#include "UI/Skill/TerSkillTreeWidget.h"

#include "UI/Skill/TerSkillNodeWidget.h"

// --- 상세 패널 배치용 관계 거리와 가림 비용 -----------------------------
void UTerSkillTreeWidget::UpdateDetailRelationDistances() const
{
    if (DetailRelationNode.Get() == SelectedNode.Get() && DetailRelationDistances.Num() == Entries.Num())
    {
        return;
    }
    DetailRelationNode = SelectedNode.Get();
    DetailOcclusionCache.bValid = false;
    DetailRelationDistances.Init(INDEX_NONE, Entries.Num());
    int32 SelectedIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        if (Entries[Index].Widget == SelectedNode)
        {
            SelectedIndex = Index;
            break;
        }
    }
    int32 Distance = 0;
    for (int32 Index = SelectedIndex; Entries.IsValidIndex(Index); Index = Entries[Index].ParentIndex)
    {
        DetailRelationDistances[Index] = Distance++;
    }
    // --- 부모가 먼저인 기존 Entries 순서를 이용해 나머지 연결 거리를 한 번에 채운다.
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const int32 Parent = Entries[Index].ParentIndex;
        if (DetailRelationDistances[Index] == INDEX_NONE && Entries.IsValidIndex(Parent)
            && DetailRelationDistances[Parent] != INDEX_NONE)
        {
            DetailRelationDistances[Index] = DetailRelationDistances[Parent] + 1;
        }
    }
}

double UTerSkillTreeWidget::GetDetailRectPenalty(const FBox2D& Panel, const FBox2D& Node, double ProximityWeight)
{
    const FVector2D Overlap = FVector2D::Max(FVector2D::ZeroVector,
        FVector2D::Min(Panel.Max, Node.Max) - FVector2D::Max(Panel.Min, Node.Min));
    const FVector2D NodeSize = Node.GetSize();
    const double Area = FMath::Max(NodeSize.X * NodeSize.Y, 1.0);
    const double OverlapRatio = Overlap.X * Overlap.Y / Area;
    // --- 직접 가리지 않는 경우도 관련 노드가 밀집한 쪽에서 조금 더 멀리 둔다.
    const double DistanceSquared = (Panel.GetCenter() - Node.GetCenter()).SizeSquared();
    return OverlapRatio + ProximityWeight * Area / (Area + DistanceSquared);
}

FVector2D UTerSkillTreeWidget::GetDetailPanelOcclusion(const FGeometry& LayerGeometry,
    const FBox2D& LeftPanel, const FBox2D& RightPanel, float AvoidancePadding, float RelatedWeight,
    float SelectedWeight, float ProximityWeight) const
{
    UpdateDetailRelationDistances();
    const FVector2D ViewSize = LayerGeometry.GetLocalSize();
    const FVector2D ViewOrigin = LayerGeometry.GetAbsolutePosition();
    const FVector2D AbsoluteSize = LayerGeometry.GetAbsoluteSize();
    const FVector4f Weights(AvoidancePadding, RelatedWeight, SelectedWeight, ProximityWeight);
    if (DetailOcclusionCache.bValid && DetailOcclusionCache.Left == LeftPanel && DetailOcclusionCache.Right == RightPanel
        && DetailOcclusionCache.ViewSize == ViewSize && DetailOcclusionCache.ViewOrigin == ViewOrigin
        && DetailOcclusionCache.AbsoluteSize == AbsoluteSize && DetailOcclusionCache.Scroll == PaintedScrollOffset
        && DetailOcclusionCache.Zoom == PaintedZoom && DetailOcclusionCache.Weights == Weights)
    {
        return DetailOcclusionCache.Scores;
    }
    FVector2D Scores = FVector2D::ZeroVector;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const UTerSkillNodeWidget* Node = Entries[Index].Widget;
        if (!Node || !IsNodeShown(Node))
        {
            continue;
        }
        const FGeometry& Geometry = GetLatestNodeGeometry(Node);
        if (Geometry.GetLocalSize().X <= 0.0f || Geometry.GetLocalSize().Y <= 0.0f)
        {
            continue;
        }
        const FVector2D Min = LayerGeometry.AbsoluteToLocal(Geometry.GetAbsolutePositionAtCoordinates(FVector2D::ZeroVector));
        const FVector2D Max = LayerGeometry.AbsoluteToLocal(Geometry.GetAbsolutePositionAtCoordinates(FVector2D::UnitVector));
        if (Max.X <= 0.0 || Max.Y <= 0.0 || Min.X >= ViewSize.X || Min.Y >= ViewSize.Y)
        {
            continue;
        }
        const FBox2D Bounds(Min - FVector2D(AvoidancePadding), Max + FVector2D(AvoidancePadding));
        const int32 Distance = DetailRelationDistances[Index];
        const double Weight = Node == SelectedNode.Get() ? SelectedWeight
            : 1.0 + (Distance != INDEX_NONE ? RelatedWeight / (1.0 + Distance) : 0.0);
        Scores.X += Weight * GetDetailRectPenalty(LeftPanel, Bounds, ProximityWeight);
        Scores.Y += Weight * GetDetailRectPenalty(RightPanel, Bounds, ProximityWeight);
    }
    DetailOcclusionCache.Left = LeftPanel;
    DetailOcclusionCache.Right = RightPanel;
    DetailOcclusionCache.ViewSize = ViewSize;
    DetailOcclusionCache.ViewOrigin = ViewOrigin;
    DetailOcclusionCache.AbsoluteSize = AbsoluteSize;
    DetailOcclusionCache.Scroll = PaintedScrollOffset;
    DetailOcclusionCache.Zoom = PaintedZoom;
    DetailOcclusionCache.Weights = Weights;
    DetailOcclusionCache.Scores = Scores;
    DetailOcclusionCache.bValid = true;
    return Scores;
}

