#include "UI/Skill/TerSkillTreeWidget.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Skill/TerSkillComponent.h"
#include "Skill/TerSkillDefinition.h"
#include "TerLogChannels.h"
#if WITH_EDITOR
#include "AssetRegistry/IAssetRegistry.h"
#endif
#include "UI/Skill/TerSkillNodeWidget.h"

namespace TerSkillTreeWidgetPrivate
{
    int32 GetSubtreeDepth(const TArray<TArray<int32>>& ChildrenOf, int32 NodeIndex)
    {
        int32 Depth = 0;
        for (const int32 Child : ChildrenOf[NodeIndex])
        {
            Depth = FMath::Max(Depth, GetSubtreeDepth(ChildrenOf, Child) + 1);
        }
        return Depth;
    }

    // --- SWidget::FindChildGeometries(protected)와 같은 방식으로 배치를 내려가며 노드 위치를 찾는다.
    // --- 보이지 않는 위젯은 배치 결과에서 빠지며, 노드를 찾으면 그 안으로는 내려가지 않는다.
    void FindNodeGeometries(const SWidget& Widget, const FGeometry& Geometry,
        const TSet<TSharedRef<SWidget>>& NodeWidgets, TMap<TSharedRef<SWidget>, FArrangedWidget>& OutGeometries)
    {
        FArrangedChildren ArrangedChildren(EVisibility::Visible);
        Widget.ArrangeChildren(Geometry, ArrangedChildren);
        for (int32 Index = 0; Index < ArrangedChildren.Num() && OutGeometries.Num() < NodeWidgets.Num(); ++Index)
        {
            const FArrangedWidget& Child = ArrangedChildren[Index];
            if (NodeWidgets.Contains(Child.Widget))
            {
                OutGeometries.Add(Child.Widget, Child);
                continue;
            }
            FindNodeGeometries(*Child.Widget, Child.Geometry, NodeWidgets, OutGeometries);
        }
    }

    bool IsRowFree(const TSet<FIntPoint>& OccupiedCells, int32 Row, int32 FirstColumn, int32 LastColumn)
    {
        for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
        {
            if (OccupiedCells.Contains(FIntPoint(Column, Row)))
            {
                return false;
            }
        }
        return true;
    }
}

UTerSkillTreeWidget::UTerSkillTreeWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    LearnedStyle.LineColor = FLinearColor(0.8f, 0.9f, 1.0f, 1.0f);
    LearnedStyle.bTintIconWithCategory = true;
    LearnedStyle.bOutlineUsesCategoryColor = true;
    AvailableStyle.IconTint = FLinearColor(1.0f, 1.0f, 1.0f, 0.85f);
    AvailableStyle.LineColor = FLinearColor(1.0f, 0.72f, 0.3f, 0.9f);
    LockedStyle.CoverTint = FLinearColor(0.35f, 0.35f, 0.35f, 1.0f);
    LockedStyle.IconTint = FLinearColor(0.4f, 0.4f, 0.4f, 0.6f);
    LockedStyle.LineColor = FLinearColor(0.3f, 0.3f, 0.3f, 0.6f);
    // --- 스크롤로 밖에 나간 노드와 선을 잘라 낸다.
    SetClipping(EWidgetClipping::ClipToBounds);
}

void UTerSkillTreeWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    ApplyFade();
    if (IsDesignTime())
    {
        // --- 디자이너는 Focus 배율로 미리 보여 준다.
        CurrentZoom = ClampZoom(ViewZoom);
    }
    ApplyCanvasTransform();
    RebuildTree();
}

float UTerSkillTreeWidget::ClampZoom(const float Zoom) const
{
    return FMath::Clamp(Zoom, MinZoom, FMath::Max(MinZoom, MaxZoom));
}

void UTerSkillTreeWidget::SetViewZoom(float InZoom)
{
    ViewZoom = ClampZoom(InZoom);
    if (IsDesignTime())
    {
        CurrentZoom = ViewZoom;
        ApplyCanvasTransform();
        return;
    }
    if (ViewMode == ETerSkillTreeViewMode::Focus)
    {
        RequestViewUpdate(false, TransitionDuration);
    }
}

void UTerSkillTreeWidget::SetIdleZoom(float InZoom)
{
    IdleZoom = ClampZoom(InZoom);
    if (ViewMode == ETerSkillTreeViewMode::Idle)
    {
        RequestViewUpdate(false, TransitionDuration);
    }
}

void UTerSkillTreeWidget::SetViewMode(const ETerSkillTreeViewMode Mode, const bool bInstant)
{
    ViewMode = Mode;
    bOpenIntroPending = false;
    RequestViewUpdate(bInstant, TransitionDuration);
}

void UTerSkillTreeWidget::PlayOpenIntro()
{
    ViewMode = ETerSkillTreeViewMode::Idle;
    const bool bIntro = OpenIntroDuration > 0.0f && !IsDesignTime();
    RequestViewUpdate(!bIntro, OpenIntroDuration);
    bOpenIntroPending = bIntro;
}

void UTerSkillTreeWidget::RequestViewUpdate(const bool bInstant, const float Duration)
{
    if (IsDesignTime())
    {
        return;
    }
    // --- 전환 도중 다시 요청하면 지금 보이는 위치에서 새 목표로 이어서 움직인다.
    bViewPending = true;
    bViewInstant = bInstant;
    ActiveTransitionDuration = Duration;
    TransitionStartOffset = ScrollOffset;
    TransitionStartZoom = CurrentZoom;
    TransitionElapsed = 0.0f;
}

void UTerSkillTreeWidget::ApplyCanvasTransform()
{
    if (!NodeCanvas)
    {
        return;
    }
    // --- 좌상단 기준으로 확대해야 '이동량 = 목표 - 노드 위치 × 배율' 계산이 단순해진다.
    NodeCanvas->SetRenderTransformPivot(FVector2D::ZeroVector);
    NodeCanvas->SetRenderTransform(FWidgetTransform(ScrollOffset, FVector2D(CurrentZoom, CurrentZoom), FVector2D::ZeroVector, 0.0f));
}

void UTerSkillTreeWidget::ApplyFade()
{
    if (!FadeLeft)
    {
        return;
    }
    FSlateBrush Brush = FadeLeft->GetBrush();
    Brush.ImageSize.X = FadeWidth;
    Brush.TintColor = FadeColor;
    FadeLeft->SetBrush(Brush);
    FadeLeft->SetVisibility(FadeWidth > 0.0f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerSkillTreeWidget::RebuildTree()
{
    Entries.Reset();
    if (!NodeCanvas)
    {
        Invalidate(EInvalidateWidgetReason::Paint);
        return;
    }

    // --- Border > CanvasPanel 등으로 감싼 노드도 찾도록 하위 전체를 계층 순서대로 훑는다.
    TArray<UTerSkillNodeWidget*> Nodes;
    UWidgetTree::ForWidgetAndChildren(NodeCanvas, [&Nodes](UWidget* Child)
    {
        if (UTerSkillNodeWidget* Node = Cast<UTerSkillNodeWidget>(Child))
        {
            Nodes.Add(Node);
        }
    });

    // --- 노드 태그로 스킬 정의를 찾아 아이콘 등을 채운다.
    // --- 런타임은 PlayerState의 스킬 컴포넌트에 등록된 정의, 디자이너는 프로젝트의 정의 에셋을 쓴다.
    const UTerSkillComponent* SkillComponent = FindSkillComponent();
#if WITH_EDITOR
    TArray<const UTerSkillDefinition*> EditorDefinitions;
    if (IsDesignTime())
    {
        TArray<FAssetData> Assets;
        IAssetRegistry::GetChecked().GetAssetsByClass(UTerSkillDefinition::StaticClass()->GetClassPathName(), Assets);
        for (const FAssetData& Asset : Assets)
        {
            if (const UTerSkillDefinition* Definition = Cast<UTerSkillDefinition>(Asset.GetAsset()))
            {
                EditorDefinitions.Add(Definition);
            }
        }
    }
#endif
    for (UTerSkillNodeWidget* Node : Nodes)
    {
        const UTerSkillDefinition* Definition = SkillComponent ? SkillComponent->GetSkillDefinition(Node->SkillTag) : nullptr;
#if WITH_EDITOR
        for (const UTerSkillDefinition* Candidate : EditorDefinitions)
        {
            if (!Definition && Candidate->SkillTag == Node->SkillTag)
            {
                Definition = Candidate;
            }
        }
#endif
        Node->SetSkillDefinition(Definition);

        const FLinearColor* CategoryColor = nullptr;
        int32 BestDepth = -1;
        for (const TPair<FGameplayTag, FLinearColor>& Pair : CategoryColors)
        {
            const int32 Depth = Pair.Key.GetGameplayTagParents().Num();
            if (Node->SkillTag.MatchesTag(Pair.Key) && Depth > BestDepth)
            {
                CategoryColor = &Pair.Value;
                BestDepth = Depth;
            }
        }
        if (CategoryColor)
        {
            Node->SetCategoryColor(*CategoryColor);
        }
    }

    TMap<FGameplayTag, int32> NodeByTag;
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        const FGameplayTag& Tag = Nodes[Index]->SkillTag;
        if (!Tag.IsValid())
        {
            continue;
        }
        if (NodeByTag.Contains(Tag))
        {
            UE_LOG(LogTer, Warning, TEXT("SkillTree %s: duplicate skill tag %s on %s."),
                *GetName(), *Tag.ToString(), *Nodes[Index]->GetName());
            continue;
        }
        NodeByTag.Add(Tag, Index);
    }

    // --- 노드마다 부모는 하나다. 이미 부모가 있는 자식 지정은 무시하므로 순환이 생기지 않는다.
    TArray<int32> ParentOf;
    ParentOf.Init(INDEX_NONE, Nodes.Num());
    TArray<TArray<int32>> ChildrenOf;
    ChildrenOf.SetNum(Nodes.Num());
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        for (const FGameplayTag& ChildTag : Nodes[Index]->ChildSkillTags)
        {
            const int32* Child = NodeByTag.Find(ChildTag);
            if (!Child || *Child == Index || ParentOf[*Child] != INDEX_NONE)
            {
                UE_LOG(LogTer, Warning, TEXT("SkillTree %s: %s child tag %s is missing or already linked."),
                    *GetName(), *Nodes[Index]->GetName(), *ChildTag.ToString());
                continue;
            }
            ParentOf[*Child] = Index;
            ChildrenOf[Index].Add(*Child);
        }
    }

    // --- 자동 배치는 루트가 들어 있는 캔버스(줄 묶음)마다 따로 칸을 채운다.
    struct FPanelLayout
    {
        TSet<FIntPoint> OccupiedCells;
        int32 NextFreeRow = 0;
        int32 GroupCount = 0;
    };
    TMap<const UPanelWidget*, FPanelLayout> PanelLayouts;
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        if (ParentOf[Index] != INDEX_NONE)
        {
            continue;
        }
        FPanelLayout& Layout = PanelLayouts.FindOrAdd(Nodes[Index]->GetParent());
        const int32 FirstEntry = Entries.Num();
        PlaceNode(Nodes, ChildrenOf, Index, INDEX_NONE, 0, Layout.NextFreeRow,
            Layout.OccupiedCells, Layout.NextFreeRow);
        for (int32 EntryIndex = FirstEntry; EntryIndex < Entries.Num(); ++EntryIndex)
        {
            Entries[EntryIndex].Group = Layout.GroupCount;
        }
        ++Layout.GroupCount;
    }

    for (FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        if (bAutoLayout)
        {
            if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Entry.Widget->Slot))
            {
                CanvasSlot->SetAutoSize(false);
                CanvasSlot->SetSize(NodeSize);
                CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
                CanvasSlot->SetPosition(LayoutOrigin + FVector2D(Entry.Column * ColumnSpacing,
                    Entry.Row * RowSpacing + Entry.Group * GroupSpacing));
            }
        }
        Entry.Widget->OnNodeClicked.AddUniqueDynamic(this, &ThisClass::HandleNodeClicked);
        Entry.Widget->OnNodeHovered.AddUniqueDynamic(this, &ThisClass::HandleNodeHovered);
        Entry.Widget->OnNodeFocused.AddUniqueDynamic(this, &ThisClass::HandleNodeFocused);
        FLinearColor HaloColor = SelectionRingColor;
        if (bFocusHaloUsesCategoryColor && Entry.Widget->HasCategoryColor())
        {
            // --- 색상은 카테고리, 진하기(알파)는 Focus Halo Color를 따른다.
            HaloColor = Entry.Widget->GetCategoryColor();
            HaloColor.A = SelectionRingColor.A;
        }
        Entry.Widget->SetSelectionColor(HaloColor);
        Entry.Widget->OnNodePressed.AddUniqueDynamic(this, &ThisClass::HandleNodePressed);
        Entry.Widget->OnNodeReleased.AddUniqueDynamic(this, &ThisClass::HandleNodeReleased);
    }
    ApplyNavigationRules();
    RefreshSkillStates();

    // --- 게임 중에는 항상 선택 노드가 있다. 기존 선택이 사라졌으면 첫 '배울 수 있음' 노드, 그다음 첫 노드를 고른다.
    if (!IsDesignTime())
    {
        const bool bSelectionAlive = SelectedNode && Entries.ContainsByPredicate(
            [this](const FTerSkillTreeLayoutEntry& Entry) { return Entry.Widget == SelectedNode; });
        if (!bSelectionAlive)
        {
            const FTerSkillTreeLayoutEntry* Initial = Entries.FindByPredicate(
                [](const FTerSkillTreeLayoutEntry& Entry) { return Entry.State == ETerSkillNodeState::Available; });
            Initial = Initial ? Initial : (Entries.IsEmpty() ? nullptr : &Entries[0]);
            SelectedNode = nullptr;
            SelectNode(Initial ? Initial->Widget.Get() : nullptr, true);
        }
    }
}

void UTerSkillTreeWidget::SelectNode(UTerSkillNodeWidget* Node, bool bInstantScroll)
{
    if (Node == SelectedNode)
    {
        return;
    }
    if (SelectedNode)
    {
        SelectedNode->SetSelected(false);
    }
    SelectedNode = Node;
    if (SelectedNode)
    {
        SelectedNode->SetSelected(true);
        // --- Idle에서는 전체 보기를 유지하고 선택 표시만 옮긴다.
        if (ViewMode == ETerSkillTreeViewMode::Focus)
        {
            RequestViewUpdate(bInstantScroll, SelectionMoveDuration);
        }
    }
    OnSkillNodeSelected.Broadcast(SelectedNode);
}

bool UTerSkillTreeWidget::ComputeViewTarget(FVector2D& OutOffset, float& OutZoom) const
{
    if (!NodeCanvas)
    {
        return false;
    }
    // --- NodeCanvas가 이 위젯 원점에서 시작하고 좌상단 기준으로 확대된다고 본다.
    const FGeometry& TreeGeometry = GetCachedGeometry();
    const FVector2D TreeSize = TreeGeometry.GetLocalSize();
    if (TreeSize.X <= 0.0f || TreeSize.Y <= 0.0f || CurrentZoom <= 0.0f)
    {
        return false;
    }
    // --- 캐시된 위치에는 지난 Paint에 적용한 이동·확대가 들어 있으므로 빼서 변환 전 캔버스 좌표로 되돌린다.
    const auto ToCanvas = [&TreeGeometry, this](const FGeometry& NodeGeometry, const FVector2D& Normal)
    {
        const FVector2D Shown = TreeGeometry.AbsoluteToLocal(NodeGeometry.GetAbsolutePositionAtCoordinates(Normal));
        return (Shown - ScrollOffset) / CurrentZoom;
    };
    const auto GetNodeGeometry = [this](const UTerSkillNodeWidget* Node) -> const FGeometry&
    {
        return GetLatestNodeGeometry(Node);
    };

    if (ViewMode == ETerSkillTreeViewMode::Focus)
    {
        OutZoom = ClampZoom(ViewZoom);
        if (!bFollowSelection || !SelectedNode)
        {
            OutOffset = ScrollOffset;
            return true;
        }
        const FGeometry& NodeGeometry = GetNodeGeometry(SelectedNode);
        if (NodeGeometry.GetLocalSize().X <= 0.0f)
        {
            return false;
        }
        OutOffset = TreeSize * FollowAnchor - ToCanvas(NodeGeometry, FVector2D(0.5f, 0.5f)) * OutZoom;
        return true;
    }

    // --- Idle: 보이는 노드 전체를 감싸는 영역을 여백 안에 맞춘다.
    FBox2D Bounds(ForceInit);
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        const FGeometry& NodeGeometry = GetNodeGeometry(Entry.Widget);
        if (!IsNodeShown(Entry.Widget) || NodeGeometry.GetLocalSize().X <= 0.0f)
        {
            continue;
        }
        Bounds += ToCanvas(NodeGeometry, FVector2D::ZeroVector);
        Bounds += ToCanvas(NodeGeometry, FVector2D::UnitVector);
    }
    if (!Bounds.bIsValid)
    {
        return false;
    }
    const FVector2D Available = (TreeSize - FVector2D(2.0f * IdleFitPadding)).ComponentMax(FVector2D(1.0f));
    const FVector2D BoundsSize = Bounds.GetSize().ComponentMax(FVector2D(1.0f));
    const float FitZoom = static_cast<float>(FMath::Min(Available.X / BoundsSize.X, Available.Y / BoundsSize.Y));
    OutZoom = ClampZoom(FMath::Min(FitZoom, IdleZoom));
    OutOffset = TreeSize * IdleAnchor - Bounds.GetCenter() * OutZoom;
    return true;
}

void UTerSkillTreeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!bViewPending || !NodeCanvas)
    {
        return;
    }
    FVector2D TargetOffset;
    float TargetZoom = CurrentZoom;
    if (!ComputeViewTarget(TargetOffset, TargetZoom))
    {
        // --- 첫 레이아웃 전이면 다음 프레임에 다시 계산한다.
        return;
    }
    if (bOpenIntroPending)
    {
        // --- Idle 목표에서 Idle Anchor 지점을 고정한 채 확대한 시점에서 출발한다.
        bOpenIntroPending = false;
        const FVector2D Anchor = MyGeometry.GetLocalSize() * IdleAnchor;
        const FVector2D AnchorContent = (Anchor - TargetOffset) / TargetZoom;
        TransitionStartZoom = ClampZoom(TargetZoom * OpenIntroZoomScale);
        TransitionStartOffset = Anchor - AnchorContent * TransitionStartZoom;
        TransitionElapsed = 0.0f;
    }
    TransitionElapsed += InDeltaTime;
    const float Alpha = (bViewInstant || ActiveTransitionDuration <= 0.0f)
        ? 1.0f : FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f);
    const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, TransitionEaseExponent);
    ScrollOffset = FMath::Lerp(TransitionStartOffset, TargetOffset, Eased);
    CurrentZoom = FMath::Lerp(TransitionStartZoom, TargetZoom, Eased);
    if (Alpha >= 1.0f)
    {
        bViewPending = false;
    }
    ApplyCanvasTransform();
}

void UTerSkillTreeWidget::PlaceNode(const TArray<UTerSkillNodeWidget*>& Nodes,
    const TArray<TArray<int32>>& ChildrenOf, int32 NodeIndex, int32 ParentIndex, int32 Column, int32 Row,
    TSet<FIntPoint>& OccupiedCells, int32& NextFreeRow)
{
    const int32 Index = Entries.AddDefaulted();
    Entries[Index].Widget = Nodes[NodeIndex];
    Entries[Index].ParentIndex = ParentIndex;
    Entries[Index].Column = Column;
    Entries[Index].Row = Row;
    OccupiedCells.Add(FIntPoint(Column, Row));
    NextFreeRow = FMath::Max(NextFreeRow, Row + 1);

    bool bPlacedFirstChild = false;
    for (const int32 Child : ChildrenOf[NodeIndex])
    {
        int32 ChildRow = Row;
        if (bPlacedFirstChild)
        {
            // --- 분기 자식은 자기 서브트리 전체 열이 비어 있는 가장 가까운 아래 행에 놓는다.
            const int32 LastColumn = Column + 1 + TerSkillTreeWidgetPrivate::GetSubtreeDepth(ChildrenOf, Child);
            ChildRow = Row + 1;
            while (!TerSkillTreeWidgetPrivate::IsRowFree(OccupiedCells, ChildRow, Column + 1, LastColumn))
            {
                ++ChildRow;
            }
        }
        bPlacedFirstChild = true;
        PlaceNode(Nodes, ChildrenOf, Child, Index, Column + 1, ChildRow, OccupiedCells, NextFreeRow);
    }
}

void UTerSkillTreeWidget::RefreshSkillStates()
{
    FGameplayTagContainer OwnerTags;
    if (bReadOwnerSkillTags && !IsDesignTime())
    {
        if (const UAbilitySystemComponent* AbilitySystem =
            UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwningPlayerPawn()))
        {
            AbilitySystem->GetOwnedGameplayTags(OwnerTags);
        }
        // --- 스킬 컴포넌트가 기록한 습득 스킬도 습득으로 본다.
        if (const UTerSkillComponent* SkillComponent = FindSkillComponent())
        {
            OwnerTags.AppendTags(SkillComponent->GetLearnedSkills());
        }
    }

    // --- Entries는 부모가 먼저 오므로 한 번의 순회로 부모 상태를 참조할 수 있다.
    for (FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        const FGameplayTag& Tag = Entry.Widget->SkillTag;
        // --- 게임 중에는 실제 습득 상태만 본다. 디자이너에는 스킬 컴포넌트가 없으므로 정의의 기본 습득 값으로 미리 보여 준다.
        const UTerSkillDefinition* Definition = Entry.Widget->GetSkillDefinition();
        const bool bPreviewDefault = IsDesignTime() && Definition && Definition->bLearnedByDefault;
        const bool bLearned = bPreviewDefault || LearnedSkillTags.HasTagExact(Tag) || OwnerTags.HasTagExact(Tag);
        const bool bParentLearned = !Entries.IsValidIndex(Entry.ParentIndex) ||
            Entries[Entry.ParentIndex].State == ETerSkillNodeState::Learned;
        Entry.State = bLearned ? ETerSkillNodeState::Learned
            : bParentLearned ? ETerSkillNodeState::Available : ETerSkillNodeState::Locked;
        Entry.Widget->ApplyState(Entry.State, GetStyle(Entry.State));
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

ETerSkillNodeState UTerSkillTreeWidget::GetSkillState(FGameplayTag SkillTag) const
{
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        if (Entry.Widget->SkillTag == SkillTag)
        {
            return Entry.State;
        }
    }
    return ETerSkillNodeState::Locked;
}

UTerSkillNodeWidget* UTerSkillTreeWidget::FindNodeBySkillTag(FGameplayTag SkillTag) const
{
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        if (Entry.Widget->SkillTag == SkillTag)
        {
            return Entry.Widget;
        }
    }
    return nullptr;
}

UWidget* UTerSkillTreeWidget::GetNavigationFocusTarget() const
{
    // --- 다시 열거나 Idle로 돌아올 때 마지막 선택 노드에 포커스가 남도록 선택 노드를 우선한다.
    if (UWidget* SelectedTarget = SelectedNode ? SelectedNode->GetNavigationFocusTarget() : nullptr)
    {
        return SelectedTarget;
    }
    APlayerController* Player = GetOwningPlayer();
    UWidget* FirstNode = nullptr;
    UWidget* FirstAvailable = nullptr;
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        UWidget* Target = Entry.Widget->GetNavigationFocusTarget();
        if (!Target)
        {
            continue;
        }
        // --- 입력 장치 전환 시 CommonUI가 다시 포커스해도 현재 노드에서 벗어나지 않게 한다.
        if (Player && Target->HasUserFocus(Player))
        {
            return Target;
        }
        FirstNode = FirstNode ? FirstNode : Target;
        if (!FirstAvailable && Entry.State == ETerSkillNodeState::Available)
        {
            FirstAvailable = Target;
        }
    }
    return FirstAvailable ? FirstAvailable : FirstNode;
}

void UTerSkillTreeWidget::ApplyNavigationRules()
{
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        UWidget* Source = Entries[Index].Widget->GetNavigationFocusTarget();
        if (!Source)
        {
            continue;
        }
        // --- 줌·스크롤·컨테이너 배치에 따라 화면 위치가 바뀌므로 이동 시점에 고른다.
        FCustomWidgetNavigationDelegate DirectionalNavigation;
        DirectionalNavigation.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(ThisClass, HandleDirectionalNavigation));
        for (const EUINavigation Direction : {EUINavigation::Up, EUINavigation::Down, EUINavigation::Left, EUINavigation::Right})
        {
            Source->SetNavigationRuleCustom(Direction, DirectionalNavigation);
        }
    }
}

const FGeometry& UTerSkillTreeWidget::GetLatestNodeGeometry(const UTerSkillNodeWidget* Node) const
{
    // --- 화면 밖으로 잘린 노드는 캐시가 갱신되지 않으므로 지난 Paint에서 배치 계산한 위치를 우선 쓴다.
    const FGeometry* Arranged = PaintNodeGeometries.Find(Node);
    return Arranged ? *Arranged : Node->GetCachedGeometry();
}

UWidget* UTerSkillTreeWidget::HandleDirectionalNavigation(EUINavigation NavigationDirection)
{
    APlayerController* Player = GetOwningPlayer();
    int32 FromIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const UWidget* Target = Entries[Index].Widget->GetNavigationFocusTarget();
        if (Player && Target && Target->HasUserFocus(Player))
        {
            FromIndex = Index;
            break;
        }
    }
    const FGeometry& TreeGeometry = GetCachedGeometry();
    if (FromIndex == INDEX_NONE || CurrentZoom <= 0.0f)
    {
        return nullptr;
    }

    // --- 줌·스크롤을 뺀 캔버스 좌표로 비교해 배율과 상관없이 같은 거리 설정이 적용되게 한다.
    const auto CanvasCenter = [this, &TreeGeometry](const UTerSkillNodeWidget* Node)
    {
        const FVector2D Shown = TreeGeometry.AbsoluteToLocal(
            GetLatestNodeGeometry(Node).GetAbsolutePositionAtCoordinates(FVector2D(0.5f, 0.5f)));
        return (Shown - ScrollOffset) / CurrentZoom;
    };
    FVector2D Forward;
    switch (NavigationDirection)
    {
    case EUINavigation::Up: Forward = FVector2D(0.0f, -1.0f); break;
    case EUINavigation::Down: Forward = FVector2D(0.0f, 1.0f); break;
    case EUINavigation::Left: Forward = FVector2D(-1.0f, 0.0f); break;
    case EUINavigation::Right: Forward = FVector2D(1.0f, 0.0f); break;
    default: return nullptr;
    }
    const FTerSkillTreeLayoutEntry& From = Entries[FromIndex];
    const FVector2D FromCenter = CanvasCenter(From.Widget);
    const float ConeTan = FMath::Tan(FMath::DegreesToRadians(NavigationConeAngle));

    UWidget* Best = nullptr;
    float BestScore = TNumericLimits<float>::Max();
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const FTerSkillTreeLayoutEntry& Entry = Entries[Index];
        UWidget* Target = Entry.Widget->GetNavigationFocusTarget();
        if (Index == FromIndex || !Target || !IsNodeShown(Entry.Widget))
        {
            continue;
        }
        const FVector2D Delta = CanvasCenter(Entry.Widget) - FromCenter;
        const float Along = static_cast<float>(FVector2D::DotProduct(Delta, Forward));
        const float Side = static_cast<float>(FMath::Abs(FVector2D::CrossProduct(Delta, Forward)));
        // --- 누른 방향 앞쪽, 각도 범위 안, 최대 거리 안의 노드만 후보다.
        if (Along <= 1.0f || Side > Along * ConeTan
            || (NavigationMaxDistance > 0.0f && Delta.Size() > NavigationMaxDistance))
        {
            continue;
        }
        float Score = Along + Side * NavigationSideWeight;
        const bool bConnected = Entry.ParentIndex == FromIndex || From.ParentIndex == Index;
        if (bConnected)
        {
            Score *= 1.0f - NavigationConnectedBonus;
        }
        if (Score < BestScore)
        {
            BestScore = Score;
            Best = Target;
        }
    }
    return Best;
}

const UTerSkillComponent* UTerSkillTreeWidget::FindSkillComponent() const
{
    const APlayerState* PlayerState = IsDesignTime() ? nullptr : GetOwningPlayerState();
    return PlayerState ? PlayerState->FindComponentByClass<UTerSkillComponent>() : nullptr;
}

bool UTerSkillTreeWidget::IsNodeShown(const UTerSkillNodeWidget* Node) const
{
    for (const UWidget* Widget = Node; Widget && Widget != NodeCanvas; Widget = Widget->GetParent())
    {
        if (!Widget->IsVisible())
        {
            return false;
        }
    }
    return true;
}

bool UTerSkillTreeWidget::GetNodeCircle(const FGeometry& TreeGeometry, const UTerSkillNodeWidget* Node,
    FVector2D& Center, float& Radius) const
{
    // --- 숨겨진 컨테이너 안의 노드는 배치 결과에 없다.
    const FGeometry* Arranged = PaintNodeGeometries.Find(Node);
    if (!Arranged)
    {
        return false;
    }
    const FGeometry& NodeGeometry = *Arranged;
    const FVector2f LocalSize = NodeGeometry.GetLocalSize();
    if (LocalSize.X <= 0.0f || LocalSize.Y <= 0.0f)
    {
        return false;
    }
    // --- 렌더 변환 공간에서 환산한다. 스크롤(NodeCanvas 렌더 이동)이 레이아웃 좌표에는 들어가지 않기 때문이다.
    const FSlateRenderTransform ToTree = TreeGeometry.GetAccumulatedRenderTransform().Inverse();
    const FSlateRenderTransform& NodeToScreen = NodeGeometry.GetAccumulatedRenderTransform();
    const FVector2f LocalCenter = LocalSize * 0.5f;
    Center = FVector2D(ToTree.TransformPoint(NodeToScreen.TransformPoint(LocalCenter)));
    const FVector2f Edge = ToTree.TransformPoint(NodeToScreen.TransformPoint(LocalCenter + FVector2f(0.5f * FMath::Min(LocalSize.X, LocalSize.Y), 0.0f)));
    Radius = (Edge - FVector2f(Center)).Size();
    return true;
}

const FTerSkillNodeStyle& UTerSkillTreeWidget::GetStyle(ETerSkillNodeState State) const
{
    switch (State)
    {
    case ETerSkillNodeState::Learned:
        return LearnedStyle;
    case ETerSkillNodeState::Available:
        return AvailableStyle;
    default:
        return LockedStyle;
    }
}

int32 UTerSkillTreeWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    // --- 이번 프레임의 Geometry로 노드 위치를 배치 계산한다. 마지막 Paint 위치는 잘린 노드에서 오래된 값이다.
    // --- 선 그리기와 시점 계산(ComputeViewTarget)이 함께 쓴다.
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        if (const TSharedPtr<SWidget> NodeWidget = Entry.Widget->GetCachedWidget())
        {
            PaintNodeWidgets.Add(NodeWidget.ToSharedRef());
        }
    }
    if (const TSharedPtr<SWidget> TreeWidget = GetCachedWidget())
    {
        TerSkillTreeWidgetPrivate::FindNodeGeometries(*TreeWidget, Geometry, PaintNodeWidgets, PaintArrangedScratch);
    }
    PaintNodeGeometries.Reset();
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        const TSharedPtr<SWidget> Widget = Entry.Widget->GetCachedWidget();
        const FArrangedWidget* Arranged = Widget ? PaintArrangedScratch.Find(Widget.ToSharedRef()) : nullptr;
        if (Arranged)
        {
            PaintNodeGeometries.Add(Entry.Widget.Get(), Arranged->Geometry);
        }
    }
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    if (LineThickness > 0.0f)
    {

        // --- 분기 선이 부모 쪽 구간을 공유하므로 밝은 상태가 위에 오도록 Locked부터 그린다.
        const ETerSkillNodeState DrawOrder[] = {
            ETerSkillNodeState::Locked, ETerSkillNodeState::Available, ETerSkillNodeState::Learned};
        for (const ETerSkillNodeState DrawState : DrawOrder)
        {
            const FLinearColor Color = GetStyle(DrawState).LineColor * Style.GetColorAndOpacityTint();
            for (const FTerSkillTreeLayoutEntry& Entry : Entries)
            {
                if (Entry.State != DrawState || !Entries.IsValidIndex(Entry.ParentIndex))
                {
                    continue;
                }
                // --- 노드 위치는 지난 레이아웃 결과다. 아직 배치되지 않았거나 숨겨진 노드는 건너뛴다.
                FVector2D ParentCenter, ChildCenter;
                float ParentRadius = 0.0f, ChildRadius = 0.0f;
                if (!GetNodeCircle(Geometry, Entries[Entry.ParentIndex].Widget, ParentCenter, ParentRadius)
                    || !GetNodeCircle(Geometry, Entry.Widget, ChildCenter, ChildRadius))
                {
                    continue;
                }
                const FVector2D Start = ParentCenter + FVector2D(ParentRadius, 0.0f);
                const FVector2D End = ChildCenter - FVector2D(ChildRadius, 0.0f);
                LinePoints.Reset();
                LinePoints.Add(Start);
                if (!FMath::IsNearlyEqual(Start.Y, End.Y, 1.0f))
                {
                    // --- 분기: 두 노드 사이 중간에서 꺾어 내려간 뒤 자식 원 왼쪽으로 들어간다.
                    const float BusX = 0.5f * (Start.X + End.X);
                    LinePoints.Add(FVector2D(BusX, Start.Y));
                    LinePoints.Add(FVector2D(BusX, End.Y));
                }
                LinePoints.Add(End);
                FSlateDrawElement::MakeLines(DrawElements, LayerId, Geometry.ToPaintGeometry(), LinePoints,
                    ESlateDrawEffect::None, Color, true, LineThickness);
            }
        }
    }
    // --- 노드는 선 위에 그린다.
    return Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId + 1, Style, bParentEnabled);
}

void UTerSkillTreeWidget::HandleNodeClicked(UTerSkillNodeWidget* NodeWidget)
{
    if (NodeWidget)
    {
        OnSkillNodeClicked.Broadcast(NodeWidget, NodeWidget->GetState());
    }
}

void UTerSkillTreeWidget::HandleNodeFocused(UTerSkillNodeWidget* NodeWidget)
{
    // --- Idle에서 포커스가 다른 노드로 옮겨졌다면(스틱 이동 등) 그 노드로 Focus 전환한다.
    const bool bEnterFocus = ViewMode == ETerSkillTreeViewMode::Idle && NodeWidget
        && NodeWidget != SelectedNode && !IsDesignTime();
    SelectNode(NodeWidget);
    if (bEnterFocus)
    {
        SetViewMode(ETerSkillTreeViewMode::Focus);
    }
}

void UTerSkillTreeWidget::HandleNodePressed(UTerSkillNodeWidget* NodeWidget)
{
    // --- 마우스로 아직 포커스되지 않은 노드를 바로 누른 경우에도 그 노드를 대상으로 한다.
    SelectNode(NodeWidget);
    // --- Idle에서 누르면 그 노드로 Focus 전환만 하고 길게 누르기 습득은 시작하지 않는다.
    if (ViewMode == ETerSkillTreeViewMode::Idle && !IsDesignTime())
    {
        SetViewMode(ETerSkillTreeViewMode::Focus);
        return;
    }
    OnSkillNodePressed.Broadcast(NodeWidget);
}

void UTerSkillTreeWidget::HandleNodeReleased(UTerSkillNodeWidget* NodeWidget)
{
    OnSkillNodeReleased.Broadcast(NodeWidget);
}

void UTerSkillTreeWidget::HandleNodeHovered(UTerSkillNodeWidget* NodeWidget, bool bHovered)
{
    if (NodeWidget)
    {
        OnSkillNodeHovered.Broadcast(NodeWidget, bHovered);
    }
}

void UTerSkillTreeWidget::ClearSlateCaches()
{
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    PaintNodeGeometries.Reset();
}

void UTerSkillTreeWidget::NativeDestruct()
{
    ClearSlateCaches();
    Super::NativeDestruct();
}

void UTerSkillTreeWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    // --- 노드 Slate 위젯 참조를 끊어 이전 월드가 GC될 수 있게 한다.
    ClearSlateCaches();
    Super::ReleaseSlateResources(bReleaseChildren);
}
