#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Layout/ArrangedWidget.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillTreeWidget.generated.h"

class UCanvasPanel;
class UImage;
class UTerSkillComponent;
class UTerSkillNodeWidget;
class UTerSkillSet;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSkillTreeNodeClicked,
    UTerSkillNodeWidget*, Node, ETerSkillNodeState, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSkillTreeNodeHovered,
    UTerSkillNodeWidget*, Node, bool, bHovered);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSkillTreeNodeEvent,
    UTerSkillNodeWidget*, Node);

// --- 연결 결과 1개. Entries는 부모가 항상 자식보다 앞에 오는 순서로 쌓인다.
USTRUCT()
struct FTerSkillTreeLayoutEntry
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<UTerSkillNodeWidget> Widget;

    int32 ParentIndex = INDEX_NONE;
    int32 Column = 0;
    int32 Row = 0;
    // --- 같은 캔버스 안에서 몇 번째 루트(카테고리)에 속하는지. 자동 배치의 그룹 여백에 쓴다.
    int32 Group = 0;
    ETerSkillNodeState State = ETerSkillNodeState::Locked;
};

// --- 디자이너에서 NodeCanvas 아래에 배치한 노드(WBP_SkillNode)를 모아 태그로 부모-자식을 연결하고 선을 그린다.
// --- 노드는 Border > CanvasPanel 등으로 감싸도 된다(NodeCanvas 하위 전체를 찾는다).
// --- 노드의 Child Skill Tags가 자식을 지정한다. 어느 노드의 자식도 아닌 노드가 루트다.
// --- 연결선은 노드의 실제 화면 위치에서 그리므로 감싼 컨테이너의 위치·여백을 따라간다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSkillTreeWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UTerSkillTreeWidget(const FObjectInitializer& ObjectInitializer);

    // ===== 1. 시점(줌·이동) =========================================================================
    // --- Focus(선택 노드 확대) 배율(1 = 원래 크기). Idle Zoom보다 크게 두면 Focus 전환 때 줌인된다. 디자이너도 이 배율로 보인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetViewZoom, Category="Skill UI|1. View", meta=(DisplayName="Focus Zoom", ClampMin="0.05", ClampMax="10"))
    float ViewZoom = 1.0f;

    // --- Idle(전체 보기) 배율. 트리가 이 배율로 화면에 다 들어가지 않으면 다 들어가도록 더 줄인다(Min Zoom까지).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetIdleZoom, Category="Skill UI|1. View", meta=(ClampMin="0.05", ClampMax="10"))
    float IdleZoom = 0.75f;

    // --- 모든 배율(Focus·Idle·화면 맞춤)의 하한/상한.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0.05", ClampMax="10"))
    float MinZoom = 0.25f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0.05", ClampMax="10"))
    float MaxZoom = 3.0f;

    // --- Idle 상태에서 트리 전체의 중심이 놓일 위치. 이 위젯 크기 기준 0~1 비율이다(0.5, 0.5 = 가운데).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View")
    FVector2D IdleAnchor = FVector2D(0.5f, 0.5f);

    // --- Idle 상태에서 트리 전체를 화면에 맞출 때 가장자리 여백(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0"))
    float IdleFitPadding = 80.0f;

    // --- Idle↔Focus 전환 시간(초). 0이면 즉시 이동한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(DisplayName="Mode Transition Duration", ClampMin="0", Units="s"))
    float TransitionDuration = 0.4f;

    // --- Focus 상태에서 다른 노드를 선택했을 때 이동 시간(초, 약 95% 도착 기준). 이동 중 다시 선택해도 속도를 이어받아 부드럽게 꺾인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0", Units="s"))
    float SelectionMoveDuration = 0.25f;

    // --- 스킬창을 열 때 Idle로 줌아웃하며 등장하는 시간(초). 0이면 연출 없이 바로 Idle로 보인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0", Units="s"))
    float OpenIntroDuration = 0.35f;

    // --- 열 때 시작 배율 = Idle 배율 × 이 값. 1보다 크면 줌인된 상태에서 줌아웃하며 등장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="0.1", ClampMax="5"))
    float OpenIntroZoomScale = 1.15f;

    // --- 전환 ease in-out 강도. 1이면 등속, 클수록 시작과 끝이 부드럽다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(ClampMin="1", ClampMax="8"))
    float TransitionEaseExponent = 3.0f;

    // --- 켜면 Focus 상태에서 선택한 노드가 Follow Anchor 위치에 오도록 NodeCanvas를 이동(스크롤)한다. 게임 중에만 동작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View")
    bool bFollowSelection = true;

    // --- Focus 상태에서 선택 노드가 놓일 위치. 이 위젯 크기 기준 0~1 비율이다(0.5, 0.5 = 가운데).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. View", meta=(EditCondition="bFollowSelection"))
    FVector2D FollowAnchor = FVector2D(0.5f, 0.5f);

    UFUNCTION(BlueprintSetter, Category="Skill Tree")
    void SetViewZoom(float InZoom);

    UFUNCTION(BlueprintSetter, Category="Skill Tree")
    void SetIdleZoom(float InZoom);

    // --- Idle(전체 보기) 또는 Focus(선택 노드 확대)로 전환한다. bInstant면 보간 없이 바로 맞춘다.
    UFUNCTION(BlueprintCallable, Category="Skill Tree")
    void SetViewMode(ETerSkillTreeViewMode Mode, bool bInstant = false);

    // --- 스킬창을 열 때 호출한다. Idle로 두고 Open Intro 설정대로 줌아웃하며 등장한다.
    UFUNCTION(BlueprintCallable, Category="Skill Tree")
    void PlayOpenIntro();

    UFUNCTION(BlueprintPure, Category="Skill Tree")
    ETerSkillTreeViewMode GetViewMode() const { return ViewMode; }

    // ===== 2. 노드·선 스타일 =========================================================================
    // --- 켜면 선택 후광을 노드의 카테고리 색으로 칠한다(카테고리 색이 없는 노드는 Focus Halo Color).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    bool bFocusHaloUsesCategoryColor = false;

    // --- 선택 후광(링) 색. 알파는 후광 전체 진하기다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style", meta=(DisplayName="Focus Halo Color"))
    FLinearColor SelectionRingColor = FLinearColor(0.2f, 0.9f, 1.0f, 1.0f);

    // --- 스킬 태그 카테고리별 노드 테두리 색(예: Ter.Skill.Dash → 파랑).
    // --- 노드 태그가 키와 같거나 그 하위이면 적용되고, 여러 키가 맞으면 더 구체적인 키가 우선한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style", meta=(Categories="Ter.Skill"))
    TMap<FGameplayTag, FLinearColor> CategoryColors;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    FTerSkillNodeStyle LearnedStyle;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    FTerSkillNodeStyle AvailableStyle;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    FTerSkillNodeStyle LockedStyle;

    // --- 연결선 두께. 0이면 선을 그리지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style", meta=(ClampMin="0"))
    float LineThickness = 2.0f;

    // --- 연결선 모양. Straight는 노드 중심끼리 잇고, Orthogonal은 가운데에서 직각으로 꺾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    ETerSkillLineStyle LineStyle = ETerSkillLineStyle::Straight;

    // --- 노드 테두리 모양. 커버(프레임) 모양과 맞춰야 선이 테두리에서 정확히 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    ETerSkillNodeShape NodeShape = ETerSkillNodeShape::HexagonPointy;

    // --- 선 끝과 노드 테두리 사이 간격(배치 단위, 줌에 따라 같이 커진다). 음수면 테두리 안으로 들어간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Style")
    float LineEndGap = 4.0f;

    // ===== 3. 가장자리 fade ==========================================================================
    // --- 왼쪽 가장자리 fade(FadeLeft 이미지) 색. 화면 배경색과 맞춘다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Fade")
    FLinearColor FadeColor = FLinearColor(0.010f, 0.014f, 0.026f, 1.0f);

    // --- fade 폭. 0이면 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Fade", meta=(ClampMin="0"))
    float FadeWidth = 220.0f;

    // ===== 4. 자동 배치 ==============================================================================
    // --- 켜면 깊이(열)/분기(행)로 노드 위치를 자동 계산한다. 끄면 디자이너에서 놓은 위치를 그대로 쓴다.
    // --- 계산은 노드가 들어 있는 CanvasPanel마다 따로 하며, 그 캔버스 안의 로컬 좌표로 놓는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout")
    bool bAutoLayout = true;

    // --- 각 캔버스 안에서 첫 노드 중심의 위치(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout", meta=(EditCondition="bAutoLayout"))
    FVector2D LayoutOrigin = FVector2D(80.0f, 80.0f);

    // --- 깊이(열) 간 노드 중심 거리.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout", meta=(ClampMin="0", EditCondition="bAutoLayout"))
    float ColumnSpacing = 180.0f;

    // --- 행 간 노드 중심 거리.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout", meta=(ClampMin="0", EditCondition="bAutoLayout"))
    float RowSpacing = 120.0f;

    // --- 같은 캔버스 안의 루트(카테고리) 사이에 추가하는 세로 여백.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout", meta=(ClampMin="0", EditCondition="bAutoLayout"))
    float GroupSpacing = 60.0f;

    // --- 자동 배치 시 노드 크기. 짧은 변의 절반을 원 반지름으로 보고 선을 원 테두리에서 잇는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Layout", meta=(EditCondition="bAutoLayout"))
    FVector2D NodeSize = FVector2D(96.0f, 96.0f);

    // ===== 5. 습득 판정(시험용) ======================================================================
    // --- 배운 상태로 표시할 추가 태그(시험·연출용). 실제 습득은 스킬 컴포넌트가 정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|5. State", meta=(Categories="Ter.Skill"))
    FGameplayTagContainer LearnedSkillTags;

    // --- 소유 플레이어 폰의 ASC 태그도 습득으로 판정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|5. State")
    bool bReadOwnerSkillTags = true;

    // --- Learned By Default를 켠 노드의 스킬 태그로 이 스킬 세트의 Default Skills를 통째로 다시 맞춘다(에디터 디자이너에서만).
    // --- Default Skills는 게임 시작 시 무료로 지급되는 기본 스킬이다. 트리를 바꾼 뒤 스킬 세트 DA도 함께 저장한다.
    UPROPERTY(EditAnywhere, Category="Skill UI|5. State")
    TObjectPtr<UTerSkillSet> DefaultSkillSet;

    // ===== 6. 패드·키보드 이동 =======================================================================
    // --- 거리는 모두 줌을 뺀 캔버스(배치) 단위다. 누른 방향에서 이 각도(±) 안에 있는 노드만 후보로 본다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|6. Navigation", meta=(ClampMin="5", ClampMax="89", Units="deg"))
    float NavigationConeAngle = 60.0f;

    // --- 점수 = 진행 방향 거리 + 옆으로 벗어난 거리 × 이 값. 클수록 정면에 가까운 노드를 고른다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|6. Navigation", meta=(ClampMin="0"))
    float NavigationSideWeight = 2.0f;

    // --- 부모·자식으로 연결된 노드의 점수를 이 비율만큼 깎는다(0 = 우대 없음, 0.3 = 30% 가깝게 취급).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|6. Navigation", meta=(ClampMin="0", ClampMax="0.95"))
    float NavigationConnectedBonus = 0.3f;

    // --- 이보다 먼 노드로는 이동하지 않는다(중심 간 직선거리). 0이면 제한하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|6. Navigation", meta=(ClampMin="0"))
    float NavigationMaxDistance = 400.0f;

    // ===== 7. 선 연출 ================================================================================
    // --- 켜면 루트에서 선택 노드까지의 연결선을 Selected Path Color로 그린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX")
    bool bHighlightSelectedPath = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(EditCondition="bHighlightSelectedPath"))
    FLinearColor SelectedPathColor = FLinearColor(1.0f, 0.78f, 0.3f, 1.0f);

    // --- 선택 경로 선 두께. 0이면 Line Thickness를 쓴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", EditCondition="bHighlightSelectedPath"))
    float SelectedPathThickness = 3.0f;

    // --- 습득 연출 1단계: 부모 → 배운 노드 선이 배움 색으로 차오르는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", Units="s"))
    float LearnFillDuration = 0.35f;

    // --- 습득 연출 2단계: 배운 노드 → 자식 노드로 선이 뻗어 나가는 시간(초). 자식들은 동시에 뻗는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", Units="s"))
    float LearnBranchDuration = 0.45f;

    // --- 1단계가 끝난 뒤 2단계를 시작하기까지의 지연(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", Units="s"))
    float LearnBranchDelay = 0.05f;

    // --- 선 진행 ease-out 강도. 1이면 등속, 클수록 끝에서 부드럽게 멈춘다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="1", ClampMax="8"))
    float LearnLineEaseExponent = 4.0f;

    // --- 선이 이만큼(화면에 보이는 길이 비율) 차오르면 도착할 노드의 Learn/Unlock Anim을 미리 재생한다. 1이면 닿을 때 재생한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", ClampMax="1"))
    float NodeAnimTriggerRatio = 0.75f;

    // ===== 8. 사운드(사운드 태그 또는 사운드 에셋) ==========================================
    // --- 다른 노드로 선택이 옮겨질 때(패드·키보드 이동, 클릭).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound SelectSound;

    // --- Idle → Focus(줌인) 전환.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound FocusEnterSound;

    // --- Focus → Idle(줌아웃) 전환.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound FocusExitSound;

    // --- 습득 연출의 선이 차오르기 시작할 때(습득 1회당 한 번).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound LineGrowSound;

    // --- 선이 Node Anim Trigger Ratio에 도달해 노드가 '배움'으로 바뀔 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound NodeLearnSound;

    // --- 선이 Node Anim Trigger Ratio에 도달해 노드가 '배울 수 있음'으로 열릴 때. 같은 프레임에 여러 개가 열려도 한 번만 재생한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|8. Sound")
    FTerSkillUISound NodeUnlockSound;

    // --- 진행 중인 선 끝에 그리는 빛(예: M_UI_SkillHalo). 비우면 그리지 않는다. 색은 새 상태의 선 색 × Line Head Tint.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX")
    FSlateBrush LineHeadBrush;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0"))
    float LineHeadSize = 32.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX")
    FLinearColor LineHeadTint = FLinearColor::White;

    // --- 선 끝 빛이 나타나는 시간(초). 선이 뻗기 시작할 때 투명·작은 상태에서 커지며 밝아진다. 0이면 바로 보인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", Units="s"))
    float LineHeadFadeInTime = 0.12f;

    // --- 선이 노드에 닿은 뒤 빛이 노드 위에 남아 사라지는 시간(초). 0이면 닿는 순간 사라진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0", Units="s"))
    float LineHeadFadeOutTime = 0.25f;

    // --- 나타날 때 시작·사라질 때 끝 크기 배율(1이면 크기 변화 없이 밝기만 바뀐다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0"))
    float LineHeadFadeScale = 0.3f;

    // --- 사라질 때 크기 배율(1 = 그대로, 1보다 크면 커지며 퍼지듯 사라진다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|7. Line FX", meta=(ClampMin="0"))
    float LineHeadFadeOutScale = 1.6f;

    // --- 캔버스의 노드를 다시 모아 연결·배치한다. Pre Construct에서 자동 호출된다.
    // --- 런타임에 노드의 태그나 Child Skill Tags를 바꿨다면 호출한다.
    UFUNCTION(BlueprintCallable, Category="Skill Tree")
    void RebuildTree();

    // --- 습득 태그를 다시 읽어 노드 상태와 선 색을 갱신한다. 스킬 습득 후 호출한다.
    // --- bAnimate면 바뀐 노드로 들어가는 선이 차오른 뒤 노드 상태가 바뀐다(습득 연출). 아니면 즉시 바뀐다.
    UFUNCTION(BlueprintCallable, Category="Skill Tree")
    void RefreshSkillStates(bool bAnimate = false);

    // --- 습득 연출 중인 선이 있는지.
    UFUNCTION(BlueprintPure, Category="Skill Tree")
    bool IsLineAnimationPlaying() const { return !LineAnims.IsEmpty(); }

    UFUNCTION(BlueprintPure, Category="Skill Tree")
    ETerSkillNodeState GetSkillState(FGameplayTag SkillTag) const;

    UFUNCTION(BlueprintPure, Category="Skill Tree")
    UTerSkillNodeWidget* FindNodeBySkillTag(FGameplayTag SkillTag) const;

    // --- 호스트 화면(UTerUIActivatableWidget)의 Get Desired Focus Target에서 반환한다.
    // --- 이미 포커스된 노드를 우선 유지하고, 없으면 첫 '배울 수 있음' 노드, 그다음 첫 노드다.
    UFUNCTION(BlueprintPure, Category="Skill Tree")
    UWidget* GetNavigationFocusTarget() const;

    // --- 노드를 선택하고 선택 링을 옮긴다. 스크롤을 켜 두었으면 그 노드로 이동한다.
    UFUNCTION(BlueprintCallable, Category="Skill Tree")
    void SelectNode(UTerSkillNodeWidget* Node, bool bInstantScroll = false);

    UFUNCTION(BlueprintPure, Category="Skill Tree")
    UTerSkillNodeWidget* GetSelectedNode() const { return SelectedNode; }

    // --- 선택 노드의 현재 화면 영역(절대 좌표, 줌·스크롤 반영). 선택이 없거나 배치 전이면 false.
    bool GetSelectedNodeAbsoluteRect(FVector2D& OutMin, FVector2D& OutMax) const;

    // --- 노드 클릭.
    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeClicked OnSkillNodeClicked;

    // --- 마우스 호버.
    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeHovered OnSkillNodeHovered;

    // --- 선택이 바뀌었다(패드 포커스·마우스 클릭). 상세 패널을 이걸로 갱신한다.
    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeEvent OnSkillNodeSelected;

    // --- 노드 버튼을 누르기 시작/뗐다. 길게 누르기 습득에 쓴다.
    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeEvent OnSkillNodePressed;

    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeEvent OnSkillNodeReleased;

    // --- 습득 연출 선이 노드에 닿아 그 노드의 상태가 바뀌었다(노드 쪽은 On State Changed도 호출된다).
    UPROPERTY(BlueprintAssignable, Category="Skill Tree")
    FTerSkillTreeNodeEvent OnLineReachedNode;

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeDestruct() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
        const FWidgetStyle& Style, bool bParentEnabled) const override;

    // --- 노드를 찾는 범위의 루트. 하위 전체에서 UTerSkillNodeWidget을 노드로 취급한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UCanvasPanel> NodeCanvas;

    // --- 왼쪽 가장자리 fade 이미지(선택 사항). Fade Color/Width가 적용된다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> FadeLeft;

private:
    void PlaceNode(const TArray<UTerSkillNodeWidget*>& Nodes, const TArray<TArray<int32>>& ChildrenOf,
        int32 NodeIndex, int32 ParentIndex, int32 Column, int32 Row,
        TSet<FIntPoint>& OccupiedCells, int32& NextFreeRow);
    const FTerSkillNodeStyle& GetStyle(ETerSkillNodeState State) const;
    // --- 소유 플레이어의 PlayerState에 있는 스킬 컴포넌트. 디자이너에서는 null이다.
    const UTerSkillComponent* FindSkillComponent() const;
    // --- 노드와 NodeCanvas 사이의 모든 컨테이너가 보이는 상태인지.
    bool IsNodeShown(const UTerSkillNodeWidget* Node) const;
    // --- 이번 Paint에서 배치 계산한 노드 위치를 이 위젯 로컬 좌표의 원으로 환산한다. 보이지 않으면 false.
    bool GetNodeCircle(const FGeometry& TreeGeometry, const UTerSkillNodeWidget* Node,
        FVector2D& Center, float& Radius) const;
    // --- 상하좌우 모두 화면 위치 기준으로 이동 시점에 고른다(HandleDirectionalNavigation).
    void ApplyNavigationRules();
    // --- 지난 Paint에서 배치 계산한 노드 Geometry. 화면 밖으로 잘린 노드도 최신 위치다. 없으면 캐시 Geometry.
    const FGeometry& GetLatestNodeGeometry(const UTerSkillNodeWidget* Node) const;
    // --- 노드 중심에서 Direction(단위 벡터) 방향으로 테두리까지의 거리. Radius는 외접원 반지름이다.
    float GetNodeEdgeDistance(float Radius, const FVector2D& Direction) const;
    // --- Entries[EntryIndex]로 들어오는 연결선의 점들(이 위젯 로컬 좌표). 노드가 배치 전이거나 숨겨지면 false.
    bool BuildEdgePoints(const FGeometry& Geometry, int32 EntryIndex, TArray<FVector2D>& OutPoints) const;
    // --- 꺾은선을 앞에서부터 Alpha(0~1) 길이만큼 잘라 OutPoints에 담고 끝점을 돌려준다.
    static FVector2D TrimPolyline(const TArray<FVector2D>& Points, float Alpha, TArray<FVector2D>& OutPoints);
    // --- 선이 노드에 닿았다: 노드 상태를 바꾸고 이벤트를 보낸다. 빛 퇴장이 끝날 때까지 연출 항목은 남는다.
    void ApplyLineArrival(int32 AnimIndex);

    UFUNCTION()
    UWidget* HandleDirectionalNavigation(EUINavigation NavigationDirection);

    UFUNCTION()
    void HandleNodeClicked(UTerSkillNodeWidget* NodeWidget);

    UFUNCTION()
    void HandleNodeHovered(UTerSkillNodeWidget* NodeWidget, bool bHovered);

    UFUNCTION()
    void HandleNodeFocused(UTerSkillNodeWidget* NodeWidget);

    UFUNCTION()
    void HandleNodePressed(UTerSkillNodeWidget* NodeWidget);

    UFUNCTION()
    void HandleNodeReleased(UTerSkillNodeWidget* NodeWidget);

    // --- 현재 시점 상태의 NodeCanvas 목표 이동량과 배율. 레이아웃 전이면 false.
    bool ComputeViewTarget(FVector2D& OutOffset, float& OutZoom) const;
    // --- 지금 위치에서 목표 시점으로 Duration(초) 동안 전환을 시작한다. 목표는 매 Tick 다시 계산한다.
    // --- bSpring이면 시간 대신 임계 감쇠 스프링으로 따라가며(현재 속도 유지), Duration은 따라가는 시간 척도다.
    void RequestViewUpdate(bool bInstant, float Duration, bool bSpring = false);
    float ClampZoom(float Zoom) const;
    // --- 노드 Slate 위젯을 잡고 있는 Paint 캐시를 비운다.
    void ClearSlateCaches();
    // --- 디자이너에서 Learned By Default 노드 태그를 Default Skill Set의 Default Skills에 맞춘다. 바뀐 경우에만 스킬 세트를 수정 상태로 만든다.
    void SyncDefaultSkillSet();
    // --- 노드 도착(열림·습득) 애니메이션과 사운드. 사운드는 같은 프레임에 같은 종류를 한 번만 낸다.
    void PlayNodeArrival(UTerSkillNodeWidget* Node, ETerSkillNodeState NewState);
    uint64 LastUnlockSoundFrame = 0;
    uint64 LastLearnSoundFrame = 0;
    // --- 줌과 스크롤을 NodeCanvas 렌더 변환에 반영한다.
    void ApplyCanvasTransform();
    // --- fade 색·폭을 FadeLeft에 반영한다.
    void ApplyFade();

    UPROPERTY(Transient)
    TArray<FTerSkillTreeLayoutEntry> Entries;

    UPROPERTY(Transient)
    TObjectPtr<UTerSkillNodeWidget> SelectedNode;

    // --- NodeCanvas 렌더 이동량. 레이아웃을 건드리지 않아 선택 이동 중에도 배치가 다시 계산되지 않는다.
    FVector2D ScrollOffset = FVector2D::ZeroVector;
    // --- 실제 적용 중인 배율. 디자이너에서는 ViewZoom, 게임 중에는 시점 전환으로 바뀐다.
    float CurrentZoom = 1.0f;

    ETerSkillTreeViewMode ViewMode = ETerSkillTreeViewMode::Idle;
    bool bViewPending = false;
    bool bViewInstant = false;
    FVector2D TransitionStartOffset = FVector2D::ZeroVector;
    float TransitionStartZoom = 1.0f;
    float TransitionElapsed = 0.0f;
    float ActiveTransitionDuration = 0.0f;
    bool bViewSpring = false;
    FVector2D ScrollVelocity = FVector2D::ZeroVector;
    float ZoomVelocity = 0.0f;
    // --- 열기 연출: 첫 목표를 계산할 수 있게 되면 확대된 시작 시점을 잡고 줌아웃한다.
    bool bOpenIntroPending = false;

    // --- Paint의 선 점 버퍼는 위젯이 소유하고 재사용한다.
    mutable TArray<FVector2D> LinePoints;
    mutable TArray<FVector2D> TrimmedPoints;

    // --- 습득 연출 중인 선 하나. EntryIndex 노드로 들어오는 선이 Delay 뒤 Duration 동안 ToState 색으로 차오른다.
    struct FTerSkillLineAnim
    {
        int32 EntryIndex = INDEX_NONE;
        ETerSkillNodeState ToState = ETerSkillNodeState::Locked;
        float Delay = 0.0f;
        float Duration = 0.0f;
        float Elapsed = 0.0f;
        bool bArrived = false;
        bool bNodeAnimPlayed = false;
    };
    TArray<FTerSkillLineAnim> LineAnims;

    // --- Paint마다 노드 위치를 배치 계산으로 구한다. 잘려서 그려지지 않은 노드도 현재 위치를 얻기 위함이다.
    // --- 아래 두 버퍼는 Paint 안에서만 쓰고 끝나기 전에 비운다(노드 Slate 위젯을 강하게 잡기 때문).
    mutable TSet<TSharedRef<SWidget>> PaintNodeWidgets;
    mutable TMap<TSharedRef<SWidget>, FArrangedWidget> PaintArrangedScratch;
    // --- 프레임 사이에 남기는 결과는 노드 약한 참조와 FGeometry뿐이다(Slate 위젯·UObject를 붙잡지 않는다).
    mutable TMap<TWeakObjectPtr<const UTerSkillNodeWidget>, FGeometry> PaintNodeGeometries;
};
