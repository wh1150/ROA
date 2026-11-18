#include "UI/Skill/TerSkillTreeWidget.h"

#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/TerSoundSubsystem.h"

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
#include "Skill/TerSkillSet.h"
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
    // --- CanvasWidget을 지나가면 그 Geometry도 OutCanvasGeometry에 담는다(노드와 같은 Paint 좌표계).
    void FindNodeGeometries(const SWidget& Widget, const FGeometry& Geometry,
        const TSet<TSharedRef<SWidget>>& NodeWidgets, TMap<TSharedRef<SWidget>, FArrangedWidget>& OutGeometries,
        const SWidget* CanvasWidget, FGeometry& OutCanvasGeometry, bool& bOutCanvasFound)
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
            if (&Child.Widget.Get() == CanvasWidget)
            {
                OutCanvasGeometry = Child.Geometry;
                bOutCanvasFound = true;
            }
            FindNodeGeometries(*Child.Widget, Child.Geometry, NodeWidgets, OutGeometries, CanvasWidget, OutCanvasGeometry, bOutCanvasFound);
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
    // --- 기본 색 체계: 배움 = 청록, 배울 수 있음 = 흰색, 잠김 = 회색. 카테고리 색은 배운 노드의 아이콘에만 쓴다.
    LearnedStyle.OutlineColor = FLinearColor(0.25f, 0.85f, 1.0f, 1.0f);
    LearnedStyle.FillColor = FLinearColor(0.02f, 0.09f, 0.11f, 0.9f);
    LearnedStyle.LineColor = FLinearColor(0.25f, 0.85f, 1.0f, 1.0f);
    LearnedStyle.bTintIconWithCategory = true;
    AvailableStyle.OutlineColor = FLinearColor(0.9f, 0.9f, 0.9f, 1.0f);
    AvailableStyle.FillColor = FLinearColor(0.04f, 0.05f, 0.06f, 0.9f);
    AvailableStyle.IconTint = FLinearColor(1.0f, 1.0f, 1.0f, 0.9f);
    AvailableStyle.LineColor = FLinearColor(0.85f, 0.85f, 0.85f, 0.8f);
    LockedStyle.OutlineColor = FLinearColor(0.35f, 0.35f, 0.35f, 1.0f);
    LockedStyle.FillColor = FLinearColor(0.03f, 0.03f, 0.04f, 0.85f);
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
    else if (bMouseDragPan || WheelZoomStep > 0.0f)
    {
        // --- 빈 곳에서도 드래그·휠을 받도록 트리 영역 자체를 히트 대상으로 둔다.
        SetVisibility(ESlateVisibility::Visible);
    }
    ApplyCanvasTransform();
    RebuildTree();
}

void TerSkillUI::PlaySound(const UObject* WorldContext, const FTerSkillUISound& UISound)
{
    if (UISound.SoundTag.IsValid())
    {
        if (UTerSoundSubsystem* SoundSubsystem = UTerSoundSubsystem::Get(WorldContext))
        {
            SoundSubsystem->PlayUI(UISound.SoundTag);
        }
        return;
    }
    if (UISound.Sound)
    {
        // --- bIsUISound: 일시정지 중에도 재생된다.
        UGameplayStatics::PlaySound2D(WorldContext, UISound.Sound, 1.0f, 1.0f, 0.0f, nullptr, nullptr, true);
    }
}

void UTerSkillTreeWidget::PlayNodeArrival(UTerSkillNodeWidget* Node, const ETerSkillNodeState NewState)
{
    if (!Node)
    {
        return;
    }
    Node->PlayStateArrivalAnimation(NewState);
    uint64& LastFrame = NewState == ETerSkillNodeState::Learned ? LastLearnSoundFrame : LastUnlockSoundFrame;
    if (LastFrame != GFrameCounter)
    {
        LastFrame = GFrameCounter;
        TerSkillUI::PlaySound(this, NewState == ETerSkillNodeState::Learned ? NodeLearnSound : NodeUnlockSound);
    }
}

void UTerSkillTreeWidget::SyncDefaultSkillSet()
{
#if WITH_EDITOR
    if (!IsDesignTime() || !DefaultSkillSet)
    {
        return;
    }
    FGameplayTagContainer Defaults;
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        // --- Learned By Default를 켠 노드만 모은다. 태그가 없거나 스킬 세트에 정의가 없으면 지급할 수 없으므로 뺀다.
        const FGameplayTag& Tag = Entry.Widget->SkillTag;
        if (!Entry.Widget->bLearnedByDefault)
        {
            continue;
        }
        if (Tag.IsValid() && DefaultSkillSet->FindDefinition(Tag))
        {
            Defaults.AddTag(Tag);
        }
        else
        {
            UE_LOG(LogTer, Warning, TEXT("SkillTree %s: default-learned node %s has no skill definition for tag %s."),
                *GetName(), *Entry.Widget->GetName(), *Tag.ToString());
        }
    }
    if (Defaults.HasAllExact(DefaultSkillSet->DefaultSkills) && DefaultSkillSet->DefaultSkills.HasAllExact(Defaults))
    {
        return;
    }
    UE_LOG(LogTer, Log, TEXT("SkillTree %s: Default Skills of %s updated: %s -> %s"), *GetName(), *DefaultSkillSet->GetName(),
        *DefaultSkillSet->DefaultSkills.ToStringSimple(), *Defaults.ToStringSimple());
    DefaultSkillSet->Modify();
    DefaultSkillSet->DefaultSkills = Defaults;
    DefaultSkillSet->MarkPackageDirty();
#endif
}

void UTerSkillTreeWidget::ClearSlateCaches()
{
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    PaintNodeGeometries.Reset();
}

void UTerSkillTreeWidget::NativeDestruct()
{
    StopLineOutro();
    StopLineIntro();
    ClearSlateCaches();
    Super::NativeDestruct();
}

void UTerSkillTreeWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    // --- 노드 Slate 위젯 참조를 끊어 이전 월드가 GC될 수 있게 한다.
    ClearSlateCaches();
    Super::ReleaseSlateResources(bReleaseChildren);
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
    if (Mode != ViewMode && !bInstant && !IsDesignTime())
    {
        TerSkillUI::PlaySound(this, Mode == ETerSkillTreeViewMode::Focus ? FocusEnterSound : FocusExitSound);
    }
    // --- Idle에서 Focus로 들어갈 때 선택된 노드를 기준으로 삼아 화면 중앙(Follow Anchor)에 둔다.
    if (Mode == ETerSkillTreeViewMode::Focus && (ViewMode != ETerSkillTreeViewMode::Focus || !FocusReferenceNode.IsValid()))
    {
        FocusReferenceNode = SelectedNode;
    }
    ViewMode = Mode;
    bOpenIntroPending = false;
    bManualView = false;
    RequestViewUpdate(bInstant, TransitionDuration);
}

void UTerSkillTreeWidget::PlayOpenIntro()
{
    ViewMode = ETerSkillTreeViewMode::Idle;
    bManualView = false;
    const bool bIntro = OpenIntroDuration > 0.0f && !IsDesignTime();
    RequestViewUpdate(!bIntro, OpenIntroDuration);
    bOpenIntroPending = bIntro;
}

void UTerSkillTreeWidget::RequestViewUpdate(const bool bInstant, const float Duration, const bool bSpring)
{
    if (IsDesignTime())
    {
        return;
    }
    // --- 전환 도중 다시 요청하면 지금 보이는 위치에서 새 목표로 이어서 움직인다.
    bViewPending = true;
    bViewInstant = bInstant;
    bViewSpring = bSpring && !bInstant;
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
    StopLineOutro();
    StopLineIntro();
    Entries.Reset();
    DetailRelationNode.Reset();
    DetailRelationDistances.Reset();
    DetailOcclusionCache.bValid = false;
    HoldPreviewIndex = INDEX_NONE;
    HoldPreviewProgress = 0.0f;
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
    bHasPaintedNodeBounds = false;
    ApplyNavigationRules();
    RefreshSkillStates();

    SyncDefaultSkillSet();

    // --- 게임 중에는 항상 선택 노드가 있다. 기존 선택이 사라졌으면 첫 '배울 수 있음' 노드, 그다음 첫 노드를 고른다.
    if (!IsDesignTime())
    {
        const bool bSelectionAlive = SelectedNode && Entries.ContainsByPredicate(
            [this](const FTerSkillTreeLayoutEntry& Entry) { return Entry.Widget == SelectedNode; });
        if (!bSelectionAlive)
        {
            const FTerSkillTreeLayoutEntry* Initial = Entries.FindByPredicate(
                [this](const FTerSkillTreeLayoutEntry& Entry) { return InitialSelection.IsValid() && Entry.Widget->GetSkillDefinition() == InitialSelection.Get(); });
            if (!Initial)
            {
                Initial = Entries.FindByPredicate(
                    [](const FTerSkillTreeLayoutEntry& Entry) { return Entry.State == ETerSkillNodeState::Available; });
            }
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
        // --- 사용자 이동으로 바뀐 선택만 소리를 낸다(화면 구성 시 첫 선택은 bInstantScroll로 들어온다).
        if (!bInstantScroll && !IsDesignTime())
        {
            TerSkillUI::PlaySound(this, SelectSound);
        }
        // --- Idle에서는 전체 보기를 유지하고 선택 표시만 옮긴다.
        if (ViewMode == ETerSkillTreeViewMode::Focus)
        {
            bManualView = false;
            // --- 노드 이동은 지금 속도를 이어받는 스프링으로 따라가 연속 이동해도 멈칫하지 않는다.
            RequestViewUpdate(bInstantScroll, SelectionMoveDuration, true);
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
    // --- 화면 위치 = Canvas Origin + Scroll Offset + 캔버스 좌표 × 배율(좌상단 기준 확대).
    const FVector2D TreeSize = GetCachedGeometry().GetLocalSize();
    if (TreeSize.X <= 0.0f || TreeSize.Y <= 0.0f || CurrentZoom <= 0.0f)
    {
        return false;
    }
    const FVector2D Origin = GetCanvasOrigin();

    // --- Idle 시점은 최근 Paint에서 모은 노드 영역을 사용하며, 첫 Paint 전에는 직접 계산한다.
    // --- Focus 치우침, 휠·드래그 한계, 배경 원근(GetViewShift)의 기준이다.
    FBox2D Bounds = PaintedNodeBounds;
    if (!bHasPaintedNodeBounds)
    {
        Bounds = FBox2D(ForceInit);
        for (const FTerSkillTreeLayoutEntry& Entry : Entries)
        {
            FVector2D Min, Max;
            if (!IsNodeShown(Entry.Widget)
                || !GetNodeCanvasPoint(Entry.Widget, FVector2D::ZeroVector, Min)
                || !GetNodeCanvasPoint(Entry.Widget, FVector2D::UnitVector, Max))
            {
                continue;
            }
            Bounds += Min;
            Bounds += Max;
        }
    }
    if (Bounds.bIsValid)
    {
        const FVector2D Available = (TreeSize - FVector2D(2.0f * IdleFitPadding)).ComponentMax(FVector2D(1.0f));
        const FVector2D BoundsSize = Bounds.GetSize().ComponentMax(FVector2D(1.0f));
        const float FitZoom = static_cast<float>(FMath::Min(Available.X / BoundsSize.X, Available.Y / BoundsSize.Y));
        IdleViewZoom = ClampZoom(FMath::Min(FitZoom, IdleZoom));
        IdleViewOffset = TreeSize * IdleAnchor - Origin - Bounds.GetCenter() * IdleViewZoom;
        CanvasBounds = Bounds;
    }

    if (bManualView)
    {
        OutOffset = ManualOffset;
        OutZoom = ManualZoom;
        return true;
    }

    if (ViewMode == ETerSkillTreeViewMode::Focus)
    {
        OutZoom = ClampZoom(ViewZoom);
        if (!bFollowSelection || !SelectedNode)
        {
            OutOffset = ScrollOffset;
            return true;
        }
        FVector2D NodeCenter;
        if (!GetNodeCanvasPoint(SelectedNode, FVector2D(0.5f, 0.5f), NodeCenter))
        {
            return false;
        }
        // --- 처음 선택한 노드는 Follow Anchor(화면 중앙)에 온다. 이후 노드는 Idle 화면에서 그 노드와 떨어진 만큼
        // --- Follow Anchor에서 치우친다(기준보다 왼쪽 노드 → 화면이 더 왼쪽으로).
        FVector2D Anchor = FollowAnchor;
        FVector2D ReferenceCenter;
        const UTerSkillNodeWidget* Reference = FocusReferenceNode.Get();
        if (Bounds.bIsValid && Reference && Reference != SelectedNode
            && GetNodeCanvasPoint(Reference, FVector2D(0.5f, 0.5f), ReferenceCenter))
        {
            Anchor += (NodeCenter - ReferenceCenter) * IdleViewZoom / TreeSize * FocusEdgeBias;
        }
        OutOffset = TreeSize * Anchor - Origin - NodeCenter * OutZoom;
        return true;
    }

    if (!Bounds.bIsValid)
    {
        return false;
    }
    OutOffset = IdleViewOffset;
    OutZoom = IdleViewZoom;
    return true;
}

void UTerSkillTreeWidget::BeginManualView()
{
    if (!bManualView)
    {
        // --- 지금 보이는 시점에서 이어서 조작한다.
        bManualView = true;
        ManualOffset = ScrollOffset;
        ManualZoom = CurrentZoom;
    }
}

void UTerSkillTreeWidget::ClampManualOffset()
{
    const FVector2D Center = GetCachedGeometry().GetLocalSize() * 0.5 - GetCanvasOrigin();
    if (!CanvasBounds.bIsValid || ManualZoom <= 0.0f)
    {
        return;
    }
    const FVector2D Content = (Center - ManualOffset) / ManualZoom;
    const FVector2D Clamped(
        FMath::Clamp(Content.X, CanvasBounds.Min.X, CanvasBounds.Max.X),
        FMath::Clamp(Content.Y, CanvasBounds.Min.Y, CanvasBounds.Max.Y));
    ManualOffset = Center - Clamped * ManualZoom;
}

FReply UTerSkillTreeWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (IsDesignTime() || !NodeCanvas || WheelZoomStep <= 0.0f || InMouseEvent.GetWheelDelta() == 0.0f)
    {
        return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
    }
    BeginManualView();
    // --- 커서 아래 지점을 고정한 채 확대·축소한다. 연속으로 굴리면 목표 배율이 쌓이고 스프링으로 따라간다.
    const float NewZoom = ClampZoom(ManualZoom * FMath::Pow(1.0f + WheelZoomStep, InMouseEvent.GetWheelDelta()));
    const FVector2D CursorPosition = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) - GetCanvasOrigin();
    const FVector2D Content = (CursorPosition - ManualOffset) / ManualZoom;
    ManualZoom = NewZoom;
    ManualOffset = CursorPosition - Content * NewZoom;
    ClampManualOffset();
    RequestViewUpdate(false, SelectionMoveDuration, true);
    return FReply::Handled();
}

FReply UTerSkillTreeWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // --- 노드 버튼이 처리하지 않은 빈 곳 클릭만 여기로 온다.
    if (IsDesignTime() || !bMouseDragPan || InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
    }
    bDragging = true;
    LastDragPosition = InMouseEvent.GetScreenSpacePosition();
    return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UTerSkillTreeWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (!bDragging || !HasMouseCapture())
    {
        return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
    }
    const FVector2D Position = InMouseEvent.GetScreenSpacePosition();
    const FVector2D Delta = InGeometry.AbsoluteToLocal(Position) - InGeometry.AbsoluteToLocal(LastDragPosition);
    LastDragPosition = Position;
    if (Delta.IsNearlyZero())
    {
        return FReply::Handled();
    }
    BeginManualView();
    const FVector2D Before = ManualOffset;
    ManualOffset += Delta;
    ClampManualOffset();
    // --- 손을 따라 바로 움직인다. 휠 확대가 진행 중이면 그 스프링은 이어서 돈다.
    ScrollOffset += ManualOffset - Before;
    ApplyCanvasTransform();
    return FReply::Handled();
}

FReply UTerSkillTreeWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (!bDragging || InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
    }
    bDragging = false;
    return FReply::Handled().ReleaseMouseCapture();
}

void UTerSkillTreeWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
    bDragging = false;
    Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

bool UTerSkillTreeWidget::GetViewShift(FVector2D& OutShift, float& OutZoomRatio) const
{
    OutShift = FVector2D::ZeroVector;
    OutZoomRatio = 1.0f;
    const FVector2D TreeSize = GetCachedGeometry().GetLocalSize();
    if (IdleViewZoom <= 0.0f || CurrentZoom <= 0.0f || TreeSize.X <= 0.0 || TreeSize.Y <= 0.0)
    {
        return false;
    }
    // --- 화면 가운데에 보이는 캔버스 지점을 Idle 때와 비교한다.
    const FVector2D Center = TreeSize * 0.5 - GetCanvasOrigin();
    const FVector2D Now = (Center - ScrollOffset) / CurrentZoom;
    const FVector2D Idle = (Center - IdleViewOffset) / IdleViewZoom;
    OutShift = (Now - Idle) * IdleViewZoom / TreeSize;
    OutZoomRatio = CurrentZoom / IdleViewZoom;
    return true;
}

bool UTerSkillTreeWidget::GetViewMapping(float& OutScale, FVector2D& OutTranslation) const
{
    OutScale = 1.0f;
    OutTranslation = FVector2D::ZeroVector;
    if (IdleViewZoom <= 0.0f || CurrentZoom <= 0.0f)
    {
        return false;
    }
    // --- 캔버스 점 p: Idle 화면 = 원점 + Idle 이동 + p × Idle 배율, 지금 화면 = 원점 + 지금 이동 + p × 지금 배율.
    const FVector2D Origin = GetCanvasOrigin();
    OutScale = CurrentZoom / IdleViewZoom;
    OutTranslation = Origin + ScrollOffset - (Origin + IdleViewOffset) * OutScale;
    return true;
}

void UTerSkillTreeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (bLineIntroPlaying)
    {
        LineIntroElapsed += InDeltaTime;
        ApplyNodeIntroFade();
        if (LineIntroElapsed >= LineIntroGrowEnd + LineIntroBlinkDuration)
        {
            bLineIntroPlaying = false;
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    if (!LineAnims.IsEmpty())
    {
        // --- 끝난 연출은 노드 상태를 바꾸고 이벤트를 보낸다. 뒤에서부터 지워 인덱스가 밀리지 않게 한다.
        for (int32 Index = LineAnims.Num() - 1; Index >= 0; --Index)
        {
            FTerSkillLineAnim& Anim = LineAnims[Index];
            Anim.Elapsed += InDeltaTime;
            const float ArriveTime = Anim.Delay + Anim.Duration;
            // --- 선이 화면상 Node Anim Trigger Ratio만큼 차오르면 도착 노드 애니메이션을 미리 재생한다.
            if (!Anim.bNodeAnimPlayed && Entries.IsValidIndex(Anim.EntryIndex))
            {
                const float Progress = Anim.Duration > 0.0f
                    ? FMath::Clamp((Anim.Elapsed - Anim.Delay) / Anim.Duration, 0.0f, 1.0f)
                    : (Anim.Elapsed >= Anim.Delay ? 1.0f : 0.0f);
                const float Shown = FMath::InterpEaseOut(0.0f, 1.0f, Progress, LearnLineEaseExponent);
                if (Progress > 0.0f && Shown >= NodeAnimTriggerRatio)
                {
                    Anim.bNodeAnimPlayed = true;
                    PlayNodeArrival(Entries[Anim.EntryIndex].Widget, Anim.ToState);
                }
            }
            if (!Anim.bArrived && Anim.Elapsed >= ArriveTime)
            {
                ApplyLineArrival(Index);
                // --- 도착 이벤트에서 연출 목록이 바뀌었을 수 있으므로 다시 확인한다.
                if (!LineAnims.IsValidIndex(Index))
                {
                    continue;
                }
            }
            // --- 도착 후 빛 퇴장 시간까지 남았다가 지운다.
            if (LineAnims[Index].bArrived && LineAnims[Index].Elapsed >= ArriveTime + LineHeadFadeOutTime)
            {
                LineAnims.RemoveAt(Index);
            }
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    // --- 멈춰 있는 시점이 목표와 어긋났으면(열 때 첫 배치 전 값으로 맞춰졌거나 화면 크기가 바뀜) 다시 따라간다.
    // --- 노드 위치는 지난 Paint 기준이므로, 그 Paint가 지금 이동·배율로 그려졌을 때만 비교해 흔들리지 않게 한다.
    if (!bViewPending && !bManualView && !bDragging && NodeCanvas && !IsDesignTime()
        && PaintedScrollOffset.Equals(ScrollOffset, 0.01) && FMath::IsNearlyEqual(PaintedZoom, CurrentZoom, 0.0001f))
    {
        FVector2D SettleOffset;
        float SettleZoom = CurrentZoom;
        if (ComputeViewTarget(SettleOffset, SettleZoom)
            && (!SettleOffset.Equals(ScrollOffset, 1.0) || !FMath::IsNearlyEqual(SettleZoom, CurrentZoom, 0.001f)))
        {
            RequestViewUpdate(false, SelectionMoveDuration, true);
        }
    }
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
        const FVector2D Anchor = MyGeometry.GetLocalSize() * IdleAnchor - GetCanvasOrigin();
        const FVector2D AnchorContent = (Anchor - TargetOffset) / TargetZoom;
        TransitionStartZoom = ClampZoom(TargetZoom * OpenIntroZoomScale);
        TransitionStartOffset = Anchor - AnchorContent * TransitionStartZoom;
        TransitionElapsed = 0.0f;
    }
    if (bViewSpring && InDeltaTime > 0.0f && SelectionMoveDuration > 0.0f)
    {
        // --- 임계 감쇠 스프링: 현재 속도를 유지한 채 새 목표로 휘어 들어간다.
        // --- 스프링 시간 척도 = 이동 시간 / 2.5로 두면 Selection Move Duration 무렵 약 95% 도착해 표기값과 체감 시간이 맞는다.
        const float SmoothingTime = FMath::Max(SelectionMoveDuration / 2.5f, 0.005f);
        FMath::CriticallyDampedSmoothing(ScrollOffset, ScrollVelocity, TargetOffset, FVector2D::ZeroVector, InDeltaTime, SmoothingTime);
        FMath::CriticallyDampedSmoothing(CurrentZoom, ZoomVelocity, TargetZoom, 0.0f, InDeltaTime, SmoothingTime);
        if (ScrollOffset.Equals(TargetOffset, 0.5) && ScrollVelocity.SizeSquared() < 1.0
            && FMath::IsNearlyEqual(CurrentZoom, TargetZoom, 0.001f) && FMath::Abs(ZoomVelocity) < 0.01f)
        {
            ScrollOffset = TargetOffset;
            CurrentZoom = TargetZoom;
            ScrollVelocity = FVector2D::ZeroVector;
            ZoomVelocity = 0.0f;
            bViewPending = false;
        }
        ApplyCanvasTransform();
        return;
    }
    const FVector2D PreviousOffset = ScrollOffset;
    const float PreviousZoom = CurrentZoom;
    TransitionElapsed += InDeltaTime;
    const float Alpha = (bViewInstant || ActiveTransitionDuration <= 0.0f)
        ? 1.0f : FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f);
    const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, TransitionEaseExponent);
    ScrollOffset = FMath::Lerp(TransitionStartOffset, TargetOffset, Eased);
    CurrentZoom = FMath::Lerp(TransitionStartZoom, TargetZoom, Eased);
    // --- 시간 기반 전환 중의 속도를 기록해 두면 이어지는 노드 이동(스프링)이 끊기지 않는다.
    const bool bTrackVelocity = !bViewInstant && InDeltaTime > 0.0f;
    ScrollVelocity = bTrackVelocity ? (ScrollOffset - PreviousOffset) / InDeltaTime : FVector2D::ZeroVector;
    ZoomVelocity = bTrackVelocity ? (CurrentZoom - PreviousZoom) / InDeltaTime : 0.0f;
    if (Alpha >= 1.0f)
    {
        bViewPending = false;
        ScrollVelocity = FVector2D::ZeroVector;
        ZoomVelocity = 0.0f;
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

FLinearColor UTerSkillTreeWidget::GetLineSourceColor(int32 EntryIndex, ETerSkillNodeState State) const
{
    FLinearColor Color = GetStyle(State).LineColor;
    if (Entries.IsValidIndex(EntryIndex))
    {
        const int32 ParentIndex = Entries[EntryIndex].ParentIndex;
        if (Entries.IsValidIndex(ParentIndex) && Entries[ParentIndex].Widget)
        {
            const float Opacity = Color.A;
            Color = Entries[ParentIndex].Widget->GetCategoryColor();
            Color.A *= Opacity;
        }
    }
    return Color;
}

void UTerSkillTreeWidget::SetLearnHoldProgress(UTerSkillNodeWidget* Node, float Progress)
{
    if (!Entries.IsValidIndex(HoldPreviewIndex) || Entries[HoldPreviewIndex].Widget != Node)
    {
        HoldPreviewIndex = INDEX_NONE;
        for (int32 Index = 0; Index < Entries.Num(); ++Index)
        {
            if (Entries[Index].Widget == Node)
            {
                HoldPreviewIndex = Index;
                break;
            }
        }
    }
    const float Value = Entries.IsValidIndex(HoldPreviewIndex)
        && Entries[HoldPreviewIndex].State == ETerSkillNodeState::Available ? FMath::Clamp(Progress, 0.0f, 1.0f) : 0.0f;
    if (HoldPreviewProgress != Value)
    {
        HoldPreviewProgress = Value;
        Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UTerSkillTreeWidget::RefreshSkillStates(const bool bAnimate)
{
    const bool bPlayAnimation = bAnimate && !IsDesignTime();
    if (!bPlayAnimation)
    {
        // --- 즉시 갱신이면 진행 중인 연출은 버리고 최종 상태로 맞춘다.
        LineAnims.Reset();
        HoldPreviewIndex = INDEX_NONE;
        HoldPreviewProgress = 0.0f;
    }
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
    // --- 연출 중에는 Entry.State가 화면에 보이는 이전 상태이므로 새 상태는 따로 계산한다.
    TArray<ETerSkillNodeState, TInlineAllocator<32>> NewStates;
    NewStates.SetNumUninitialized(Entries.Num());
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        FTerSkillTreeLayoutEntry& Entry = Entries[Index];
        const FGameplayTag& Tag = Entry.Widget->SkillTag;
        // --- 게임 중에는 실제 습득 상태만 본다. 디자이너에는 스킬 컴포넌트가 없으므로 Learned By Default 노드를 배운 것으로 미리 보여 준다.
        const bool bPreviewDefault = IsDesignTime() && Entry.Widget->bLearnedByDefault;
        const bool bLearned = bPreviewDefault || LearnedSkillTags.HasTagExact(Tag) || OwnerTags.HasTagExact(Tag);
        const bool bParentLearned = !Entries.IsValidIndex(Entry.ParentIndex) ||
            NewStates[Entry.ParentIndex] == ETerSkillNodeState::Learned;
        const ETerSkillNodeState NewState = bLearned ? ETerSkillNodeState::Learned
            : bParentLearned ? ETerSkillNodeState::Available : ETerSkillNodeState::Locked;
        NewStates[Index] = NewState;

        // --- 같은 노드에 이전 연출이 남아 있으면 새 결과로 대체한다.
        LineAnims.RemoveAll([Index](const FTerSkillLineAnim& Anim) { return Anim.EntryIndex == Index; });
        if (bPlayAnimation && NewState != Entry.State && Entries.IsValidIndex(Entry.ParentIndex))
        {
            // --- 배운 노드: 부모에서 선이 차오른다. 열린 자식: 부모의 차오름이 끝난 뒤 뻗어 나간다.
            FTerSkillLineAnim& Anim = LineAnims.AddDefaulted_GetRef();
            Anim.EntryIndex = Index;
            Anim.ToState = NewState;
            if (NewState == ETerSkillNodeState::Learned)
            {
                // --- 홀드로 이미 다 채운 선은 처음부터 재생하지 않고 도착 연출만 이어간다.
                Anim.Duration = Index == HoldPreviewIndex && HoldPreviewProgress >= 1.0f ? 0.0f : LearnFillDuration;
            }
            else
            {
                const FTerSkillLineAnim* ParentAnim = LineAnims.FindByPredicate(
                    [&Entry](const FTerSkillLineAnim& Other) { return Other.EntryIndex == Entry.ParentIndex; });
                Anim.Delay = (ParentAnim ? ParentAnim->Delay + ParentAnim->Duration : 0.0f) + LearnBranchDelay;
                Anim.Duration = LearnBranchDuration;
            }
            continue;
        }
        const ETerSkillNodeState PreviousState = Entry.State;
        Entry.State = NewState;
        // --- 연출 중 바로 바뀌는 노드(부모 없는 루트 등)도 색은 천천히 바꾸고 도착 애니메이션을 재생한다.
        const bool bAnimatedChange = bPlayAnimation && Entry.State != PreviousState;
        Entry.Widget->ApplyState(Entry.State, GetStyle(Entry.State), bAnimatedChange);
        if (bAnimatedChange)
        {
            PlayNodeArrival(Entry.Widget, Entry.State);
        }
    }
    if (bPlayAnimation && !LineAnims.IsEmpty())
    {
        TerSkillUI::PlaySound(this, LineGrowSound);
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSkillTreeWidget::ApplyLineArrival(const int32 AnimIndex)
{
    FTerSkillLineAnim& Anim = LineAnims[AnimIndex];
    Anim.bArrived = true;
    if (!Entries.IsValidIndex(Anim.EntryIndex))
    {
        return;
    }
    FTerSkillTreeLayoutEntry& Entry = Entries[Anim.EntryIndex];
    Entry.State = Anim.ToState;
    // --- 선이 닿은 노드는 색이 천천히 바뀐다(노드의 State Blend Duration).
    Entry.Widget->ApplyState(Entry.State, GetStyle(Entry.State), true);
    // --- 진행도 기준으로 아직 재생하지 않았다면(비율 1 등) 닿는 순간 재생한다.
    if (!Anim.bNodeAnimPlayed)
    {
        Anim.bNodeAnimPlayed = true;
        PlayNodeArrival(Entry.Widget, Entry.State);
    }
    OnLineReachedNode.Broadcast(Entry.Widget);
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

bool UTerSkillTreeWidget::GetSelectedNodeAbsoluteRect(FVector2D& OutMin, FVector2D& OutMax) const
{
    if (!SelectedNode || !IsNodeShown(SelectedNode))
    {
        return false;
    }
    const FGeometry& NodeGeometry = GetLatestNodeGeometry(SelectedNode);
    if (NodeGeometry.GetLocalSize().X <= 0.0f)
    {
        return false;
    }
    OutMin = NodeGeometry.GetAbsolutePositionAtCoordinates(FVector2D::ZeroVector);
    OutMax = NodeGeometry.GetAbsolutePositionAtCoordinates(FVector2D::UnitVector);
    return true;
}

bool UTerSkillTreeWidget::BuildEdgePoints(const FGeometry& Geometry, const int32 EntryIndex, TArray<FVector2D>& OutPoints) const
{
    OutPoints.Reset();
    if (!Entries.IsValidIndex(EntryIndex) || !Entries.IsValidIndex(Entries[EntryIndex].ParentIndex))
    {
        return false;
    }
    // --- 노드 위치는 이번 Paint의 배치 계산 결과다. 아직 배치되지 않았거나 숨겨진 노드는 건너뛴다.
    FVector2D ParentCenter, ChildCenter;
    float ParentRadius = 0.0f, ChildRadius = 0.0f;
    if (!GetNodeCircle(Geometry, Entries[Entries[EntryIndex].ParentIndex].Widget, ParentCenter, ParentRadius)
        || !GetNodeCircle(Geometry, Entries[EntryIndex].Widget, ChildCenter, ChildRadius))
    {
        return false;
    }
    // --- 선은 노드 테두리(모양별)에서 Line End Gap만큼 떨어져 시작·끝난다.
    const float Gap = LineEndGap * CurrentZoom;
    if (LineStyle == ETerSkillLineStyle::Trace)
    {
        // --- 중심끼리 대각선(45도)-직선-대각선 경로를 만든다. 직선은 두 노드 사이 차이가 큰 축을 따른다.
        const FVector2D Delta = ChildCenter - ParentCenter;
        const FVector2D Abs = Delta.GetAbs();
        const FVector2D Sign(Delta.X < 0.0 ? -1.0 : 1.0, Delta.Y < 0.0 ? -1.0 : 1.0);
        const FVector2D Diagonal = Sign * FMath::Min(Abs.X, Abs.Y);
        const FVector2D Run = Abs.X >= Abs.Y ? FVector2D(Delta.X - Diagonal.X, 0.0) : FVector2D(0.0, Delta.Y - Diagonal.Y);
        const double Bend = FMath::Clamp(Entries[EntryIndex].Widget->LineBend, 0.0f, 1.0f);
        const FVector2D Corner = ParentCenter + Diagonal * Bend;
        const FVector2D Path[] = { ParentCenter, Corner, Corner + Run, ChildCenter };
        TArray<FVector2D, TInlineAllocator<4>> Points;
        for (const FVector2D& Point : Path)
        {
            if (Points.IsEmpty() || !Points.Last().Equals(Point, 0.01))
            {
                Points.Add(Point);
            }
        }
        if (Points.Num() < 2)
        {
            return false;
        }
        // --- 양 끝을 첫·마지막 구간 방향의 테두리 거리만큼 경로를 따라 잘라 낸다. 노드 안에 묻힌 짧은 구간은 빠진다.
        const double StartCut = GetNodeEdgeDistance(ParentRadius, (Points[1] - Points[0]).GetSafeNormal()) + Gap;
        const double EndCut = GetNodeEdgeDistance(ChildRadius, (Points.Last(1) - Points.Last()).GetSafeNormal()) + Gap;
        double Total = 0.0;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            Total += FVector2D::Distance(Points[Index - 1], Points[Index]);
        }
        if (Total <= StartCut + EndCut)
        {
            return false;
        }
        double Walked = 0.0;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            const double Length = FVector2D::Distance(Points[Index - 1], Points[Index]);
            const double From = FMath::Max(StartCut - Walked, 0.0);
            const double To = FMath::Min(Total - EndCut - Walked, Length);
            if (To > From)
            {
                if (OutPoints.IsEmpty())
                {
                    OutPoints.Add(FMath::Lerp(Points[Index - 1], Points[Index], From / Length));
                }
                OutPoints.Add(FMath::Lerp(Points[Index - 1], Points[Index], To / Length));
            }
            Walked += Length;
        }
        return OutPoints.Num() >= 2;
    }
    FVector2D Start, End;
    if (LineStyle == ETerSkillLineStyle::Straight)
    {
        const FVector2D Direction = (ChildCenter - ParentCenter).GetSafeNormal();
        Start = ParentCenter + Direction * (GetNodeEdgeDistance(ParentRadius, Direction) + Gap);
        End = ChildCenter - Direction * (GetNodeEdgeDistance(ChildRadius, -Direction) + Gap);
    }
    else
    {
        Start = ParentCenter + FVector2D(GetNodeEdgeDistance(ParentRadius, FVector2D(1.0f, 0.0f)) + Gap, 0.0f);
        End = ChildCenter - FVector2D(GetNodeEdgeDistance(ChildRadius, FVector2D(-1.0f, 0.0f)) + Gap, 0.0f);
    }
    OutPoints.Add(Start);
    if (LineStyle == ETerSkillLineStyle::Orthogonal && !FMath::IsNearlyEqual(Start.Y, End.Y, 1.0))
    {
        // --- 분기: 두 노드 사이 중간에서 꺾어 내려간 뒤 자식 왼쪽으로 들어간다.
        const double BusX = 0.5 * (Start.X + End.X);
        OutPoints.Add(FVector2D(BusX, Start.Y));
        OutPoints.Add(FVector2D(BusX, End.Y));
    }
    OutPoints.Add(End);
    return true;
}

FVector2D UTerSkillTreeWidget::TrimPolyline(const TArray<FVector2D>& Points, const float Alpha, TArray<FVector2D>& OutPoints)
{
    OutPoints.Reset();
    if (Points.IsEmpty())
    {
        return FVector2D::ZeroVector;
    }
    double Total = 0.0;
    for (int32 Index = 1; Index < Points.Num(); ++Index)
    {
        Total += FVector2D::Distance(Points[Index - 1], Points[Index]);
    }
    double Remaining = Total * FMath::Clamp(Alpha, 0.0f, 1.0f);
    OutPoints.Add(Points[0]);
    for (int32 Index = 1; Index < Points.Num(); ++Index)
    {
        const double Length = FVector2D::Distance(Points[Index - 1], Points[Index]);
        if (Remaining <= Length)
        {
            const FVector2D Head = Length > 0.0
                ? FMath::Lerp(Points[Index - 1], Points[Index], Remaining / Length) : Points[Index];
            OutPoints.Add(Head);
            return Head;
        }
        Remaining -= Length;
        OutPoints.Add(Points[Index]);
    }
    return Points.Last();
}

float UTerSkillTreeWidget::GetNodeEdgeDistance(const float Radius, const FVector2D& Direction) const
{
    if (NodeShape == ETerSkillNodeShape::Circle || Direction.IsNearlyZero())
    {
        return Radius;
    }
    // --- 정육각형: 변까지의 거리 = 내접원 반지름 / cos(방향과 가장 가까운 변 법선 사이 각).
    // --- 위가 뾰족하면 변 법선이 0°·60°, 위가 평평하면 30°·90°에 있다(첫 사분면 기준).
    const float Angle = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Direction.Y), FMath::Abs(Direction.X))));
    const float NormalAngle = NodeShape == ETerSkillNodeShape::HexagonPointy
        ? (Angle < 30.0f ? 0.0f : 60.0f)
        : (Angle < 60.0f ? 30.0f : 90.0f);
    const float InRadius = Radius * 0.8660254f;
    return InRadius / FMath::Cos(FMath::DegreesToRadians(Angle - NormalAngle));
}

bool UTerSkillTreeWidget::GetNodeCanvasPoint(const UTerSkillNodeWidget* Node, const FVector2D& Normal, FVector2D& OutPoint) const
{
    const FGeometry& NodeGeometry = GetLatestNodeGeometry(Node);
    if (!NodeCanvas || NodeGeometry.GetLocalSize().X <= 0.0f)
    {
        return false;
    }
    // --- 레이아웃 변환에는 렌더 변환(시점 이동·확대)이 들어가지 않으므로 NodeCanvas 기준 위치는 시점과 무관하다.
    // --- 노드와 캔버스는 같은 Paint에서 배치 계산한 Geometry를 써서 같은 좌표계로 비교한다.
    const FGeometry& CanvasGeometry = bHasPaintCanvasGeometry ? PaintCanvasGeometry : NodeCanvas->GetCachedGeometry();
    const FVector2D NodeLocal = FVector2D(NodeGeometry.GetLocalSize()) * Normal;
    const FVector2D Absolute = FVector2D(NodeGeometry.GetAccumulatedLayoutTransform().TransformPoint(NodeLocal));
    OutPoint = FVector2D(Inverse(CanvasGeometry.GetAccumulatedLayoutTransform()).TransformPoint(Absolute));
    return true;
}

FVector2D UTerSkillTreeWidget::GetCanvasOrigin() const
{
    if (!NodeCanvas)
    {
        return FVector2D::ZeroVector;
    }
    if (bHasPaintCanvasGeometry)
    {
        return PaintCanvasOrigin;
    }
    const FVector2D CanvasAbsolute = FVector2D(NodeCanvas->GetCachedGeometry().GetAccumulatedLayoutTransform().GetTranslation());
    return FVector2D(Inverse(GetCachedGeometry().GetAccumulatedLayoutTransform()).TransformPoint(CanvasAbsolute));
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
    if (FromIndex == INDEX_NONE || CurrentZoom <= 0.0f)
    {
        return nullptr;
    }

    // --- 줌·스크롤을 뺀 캔버스 좌표로 비교해 배율과 상관없이 같은 거리 설정이 적용되게 한다.
    const auto CanvasCenter = [this](const UTerSkillNodeWidget* Node)
    {
        FVector2D Center = FVector2D::ZeroVector;
        GetNodeCanvasPoint(Node, FVector2D(0.5f, 0.5f), Center);
        return Center;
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
    PaintedScrollOffset = ScrollOffset;
    PaintedZoom = CurrentZoom;
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    PaintNodeGeometries.Reset();
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        if (const TSharedPtr<SWidget> NodeWidget = Entry.Widget->GetCachedWidget())
        {
            PaintNodeWidgets.Add(NodeWidget.ToSharedRef());
        }
    }
    if (const TSharedPtr<SWidget> TreeWidget = GetCachedWidget())
    {
        const TSharedPtr<SWidget> CanvasWidget = NodeCanvas ? NodeCanvas->GetCachedWidget() : nullptr;
        bool bCanvasFound = false;
        TerSkillTreeWidgetPrivate::FindNodeGeometries(*TreeWidget, Geometry, PaintNodeWidgets, PaintArrangedScratch,
            CanvasWidget.Get(), PaintCanvasGeometry, bCanvasFound);
        bHasPaintCanvasGeometry = bCanvasFound;
        if (bCanvasFound)
        {
            // --- 변환 전 NodeCanvas 왼쪽 위가 이 위젯 로컬 좌표에서 놓인 곳.
            const FVector2D CanvasAbsolute = FVector2D(PaintCanvasGeometry.GetAccumulatedLayoutTransform().GetTranslation());
            PaintCanvasOrigin = FVector2D(Inverse(Geometry.GetAccumulatedLayoutTransform()).TransformPoint(CanvasAbsolute));
        }
    }
    // --- 이미 순회하는 Paint에서 영역을 함께 저장해 Tick의 전체 노드 재탐색을 없앤다.
    PaintedNodeBounds = FBox2D(ForceInit);
    // --- 결과는 노드 약한 참조 → FGeometry로 옮기고, Slate 위젯을 잡는 버퍼는 이번 Paint 안에서 비운다.
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        const TSharedPtr<SWidget> NodeWidget = Entry.Widget->GetCachedWidget();
        if (const FArrangedWidget* Arranged = NodeWidget ? PaintArrangedScratch.Find(NodeWidget.ToSharedRef()) : nullptr)
        {
            PaintNodeGeometries.Add(Entry.Widget.Get(), Arranged->Geometry);
            FVector2D Min, Max;
            if (IsNodeShown(Entry.Widget)
                && GetNodeCanvasPoint(Entry.Widget, FVector2D::ZeroVector, Min)
                && GetNodeCanvasPoint(Entry.Widget, FVector2D::UnitVector, Max))
            {
                PaintedNodeBounds += Min;
                PaintedNodeBounds += Max;
            }
        }
    }
    bHasPaintedNodeBounds = true;
    PaintNodeWidgets.Reset();
    PaintArrangedScratch.Reset();
    if (LineThickness > 0.0f)
    {
        FLinearColor Tint = Style.GetColorAndOpacityTint();
        // --- 등장 연출 중에는 선을 뻗은 만큼만 그리고 불투명도를 낮췄다가 깜빡이며 1로 올린다.
        Tint.A *= GetLineIntroOpacity();
        const auto DrawEdge = [this, &Geometry, &DrawElements, LayerId](const int32 Index, const FLinearColor& Color, const float Thickness)
        {
            const float Reveal = GetLineIntroReveal(Index) * GetLineOutroReveal(Index);
            const float ExitAlpha = GetLineOutroOpacity(Index);
            if (ExitAlpha <= 0.0f || Reveal <= 0.0f || !BuildEdgePoints(Geometry, Index, LinePoints))
            {
                return;
            }
            const TArray<FVector2D>* Points = &LinePoints;
            if (Reveal < 1.0f)
            {
                TrimPolyline(LinePoints, Reveal, TrimmedPoints);
                Points = &TrimmedPoints;
            }
            FLinearColor ShownColor = Color;
            ShownColor.A *= ExitAlpha;
            FSlateDrawElement::MakeLines(DrawElements, LayerId, Geometry.ToPaintGeometry(), *Points,
                ESlateDrawEffect::None, ShownColor, true, Thickness);
        };
        // --- 루트에서 선택 노드까지의 경로. 노드 i가 경로에 있으면 i로 들어오는 선이 경로 선이다.
        TArray<bool, TInlineAllocator<32>> OnPath;
        OnPath.Init(false, Entries.Num());
        if (bHighlightSelectedPath && SelectedNode)
        {
            int32 PathIndex = Entries.IndexOfByPredicate(
                [this](const FTerSkillTreeLayoutEntry& Entry) { return Entry.Widget == SelectedNode; });
            while (Entries.IsValidIndex(PathIndex))
            {
                // --- 이미 배운 노드로 들어오는 선은 배움 색을 유지한다. 경로 강조는 아직 배우지 않은 구간에만 쓴다.
                OnPath[PathIndex] = Entries[PathIndex].State != ETerSkillNodeState::Learned;
                PathIndex = Entries[PathIndex].ParentIndex;
            }
        }

        // --- 분기 선이 부모 쪽 구간을 공유하므로 밝은 상태가 위에 오도록 Locked부터 그린다. 경로 선은 그 위에 따로 그린다.
        const ETerSkillNodeState DrawOrder[] = {
            ETerSkillNodeState::Locked, ETerSkillNodeState::Available, ETerSkillNodeState::Learned};
        for (const ETerSkillNodeState DrawState : DrawOrder)
        {
            const FLinearColor Color = GetStyle(DrawState).LineColor * Tint;
            for (int32 Index = 0; Index < Entries.Num(); ++Index)
            {
                if (Entries[Index].State != DrawState || OnPath[Index])
                {
                    continue;
                }
                DrawEdge(Index, DrawState == ETerSkillNodeState::Learned ? GetLineSourceColor(Index, DrawState) * Tint : Color, LineThickness);
            }
        }
        const float PathThickness = SelectedPathThickness > 0.0f ? SelectedPathThickness : LineThickness;
        for (int32 Index = 0; Index < Entries.Num(); ++Index)
        {
            if (OnPath[Index])
            {
                DrawEdge(Index, SelectedPathColor * Tint, PathThickness);
            }
        }

        // --- 습득 연출: 이전 상태 선 위에 새 상태 색 선을 진행도만큼 덧그리고, 끝에 빛을 둔다.
        const bool bDrawHead = LineHeadBrush.GetResourceObject() != nullptr && LineHeadSize > 0.0f;
        for (const FTerSkillLineAnim& Anim : LineAnims)
        {
            const float Progress = Anim.Duration > 0.0f
                ? FMath::Clamp((Anim.Elapsed - Anim.Delay) / Anim.Duration, 0.0f, 1.0f)
                : (Anim.Elapsed >= Anim.Delay ? 1.0f : 0.0f);
            if (Progress <= 0.0f || !BuildEdgePoints(Geometry, Anim.EntryIndex, LinePoints))
            {
                continue;
            }
            const float Alpha = FMath::InterpEaseOut(0.0f, 1.0f, Progress, LearnLineEaseExponent);
            const FVector2D Head = TrimPolyline(LinePoints, Alpha, TrimmedPoints);
            FLinearColor Color = GetLineSourceColor(Anim.EntryIndex, Anim.ToState) * Tint;
            Color.A *= GetLineOutroOpacity(Anim.EntryIndex);
            const float Thickness = OnPath[Anim.EntryIndex] ? PathThickness : LineThickness;
            FSlateDrawElement::MakeLines(DrawElements, LayerId, Geometry.ToPaintGeometry(), TrimmedPoints,
                ESlateDrawEffect::None, Color, true, Thickness);
            if (bDrawHead)
            {
                // --- 등장: 뻗기 시작부터 Fade In 동안 작고 투명한 상태에서 커지며 밝아진다.
                // --- 퇴장: 노드에 닿은 뒤 Fade Out 동안 그 자리에서 퍼지며 사라진다.
                const float Local = Anim.Elapsed - Anim.Delay;
                const float FadeIn = LineHeadFadeInTime > 0.0f ? FMath::Clamp(Local / LineHeadFadeInTime, 0.0f, 1.0f) : 1.0f;
                const float AfterArrive = Local - Anim.Duration;
                const float FadeOut = AfterArrive <= 0.0f ? 0.0f
                    : (LineHeadFadeOutTime > 0.0f ? FMath::Clamp(AfterArrive / LineHeadFadeOutTime, 0.0f, 1.0f) : 1.0f);
                const float Opacity = FMath::InterpEaseOut(0.0f, 1.0f, FadeIn, 2.0f) * (1.0f - FMath::InterpEaseIn(0.0f, 1.0f, FadeOut, 2.0f));
                if (Opacity > 0.0f)
                {
                    const float Scale = FMath::Lerp(LineHeadFadeScale, 1.0f, FMath::InterpEaseOut(0.0f, 1.0f, FadeIn, 2.0f))
                        * FMath::Lerp(1.0f, LineHeadFadeOutScale, FMath::InterpEaseOut(0.0f, 1.0f, FadeOut, 2.0f));
                    const FVector2D HeadSize(LineHeadSize * CurrentZoom * Scale);
                    FLinearColor HeadColor = Color * LineHeadTint;
                    HeadColor.A *= Opacity;
                    FSlateDrawElement::MakeBox(DrawElements, LayerId,
                        Geometry.ToPaintGeometry(HeadSize, FSlateLayoutTransform(Head - HeadSize * 0.5f)),
                        &LineHeadBrush, ESlateDrawEffect::None, HeadColor);
                }
            }
        }
        // --- 누르는 동안 실시간으로 채우고, 취소하면 상세 패널의 복귀 커브 값으로 뒤로 거둔다.
        if (HoldPreviewProgress > 0.0f && Entries.IsValidIndex(HoldPreviewIndex)
            && Entries[HoldPreviewIndex].State == ETerSkillNodeState::Available
            && BuildEdgePoints(Geometry, HoldPreviewIndex, LinePoints))
        {
            TrimPolyline(LinePoints, HoldPreviewProgress, TrimmedPoints);
            FLinearColor PreviewColor = GetLineSourceColor(HoldPreviewIndex, ETerSkillNodeState::Learned) * Tint;
            PreviewColor.A *= GetLineOutroOpacity(HoldPreviewIndex);
            FSlateDrawElement::MakeLines(DrawElements, LayerId, Geometry.ToPaintGeometry(), TrimmedPoints,
                ESlateDrawEffect::None, PreviewColor,
                true, OnPath[HoldPreviewIndex] ? PathThickness : LineThickness);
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
    // --- 휠·드래그로 옮긴 뒤 이미 선택된 노드를 다시 눌러도 그 노드로 다시 포커싱한다.
    if (bManualView && NodeWidget == SelectedNode && !IsDesignTime())
    {
        bManualView = false;
        RequestViewUpdate(false, SelectionMoveDuration, true);
    }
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
