#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/Guide/TerUIGuideTargetProvider.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillScreenWidget.generated.h"

struct FStreamableHandle;
struct FTerUIGuideChangedMessage;
class IInputProcessor;
class UButton;
class UCurveFloat;
class UImage;
class URetainerBox;
class UMaterialInstanceDynamic;
class UTextBlock;
class UWidgetAnimation;
class USizeBox;
class UTerSkillDetailWidget;
class UTerSkillNodeWidget;
class UTerSkillTreeWidget;

// --- 링 그룹별 등장 시간. Delay는 링 등장 단계 시작 기준 초이며 그룹들은 서로 겹쳐 재생된다.
USTRUCT(BlueprintType)
struct FTerSkillRingReveal
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring Reveal")
    FName WidgetName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring Reveal", meta=(ClampMin="0", Units="s"))
    float Delay = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring Reveal", meta=(ClampMin="0", Units="s"))
    float Duration = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring Reveal", meta=(ClampMin="0"))
    int32 BlinkCount = 3;
};

// --- 스킬 화면: 스킬트리와 상세 패널을 묶고, 길게 누르기가 끝나면 스킬 컴포넌트로 습득한다.
// --- 키보드·패드: 노드 포커스 = 선택, UI Confirm 길게 누르기 = 습득, 해제 = 취소.
// --- 마우스: 노드 클릭 = 선택, 비용 버튼 길게 누르기 = 습득.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSkillScreenWidget : public UTerUIActivatableWidget, public ITerUIGuideTargetProvider
{
    GENERATED_BODY()

public:
    UTerSkillScreenWidget(const FObjectInitializer& ObjectInitializer);

    // --- 가이드 텍스트 박스 대상: 스킬 태그 이름이 같은 노드.
    virtual UWidget* FindGuideTarget(FName TargetId) const override;

    // --- 뒤로가기: Focus면 전체 보기로, 전체 보기면 닫는다.
    void RequestSkillBack();
    bool IsClosing() const;

    // --- 버튼이 해제를 소비하기 전에, 이 화면에서 시작한 습득 키의 홀드를 취소한다.
    bool HandleLearnKeyReleased(const FKeyEvent& Event);

    // --- 상세 패널 폭(DetailBox).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Look", meta=(ClampMin="100"))
    float DetailPanelWidth = 350.0f;

    // ===== 상세 패널 위치(Follow Node는 Overlay/Canvas 지원, Focus 상태에서만 보인다) =====
    // --- Docked: 화면 한쪽에 고정(트리 Follow Anchor를 반대쪽에 두면 선택 노드를 가리지 않는다). Follow Node: 선택 노드 옆.
    // --- Node Offset: SkillDetailOverlay(Overlay 구성)를 선택 노드 중심 + 노드의 Detail Offset으로 옮긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel")
    ETerSkillDetailPlacement DetailPlacement = ETerSkillDetailPlacement::NodeOffset;

    // --- Docked 위치. 화면 크기 기준 0~1 비율이며 패널의 같은 비율 지점을 맞춘다(1, 0.5 = 오른쪽 가운데).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(EditCondition="DetailPlacement==ETerSkillDetailPlacement::Docked"))
    FVector2D DetailDockAnchor = FVector2D(1.0f, 0.5f);

    // --- Follow Node: 노드와 패널 사이 가로 간격.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    float DetailNodeGap = 24.0f;

    // --- 화면 가장자리와 패널 사이 최소 여백(두 방식 공통).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0"))
    float DetailScreenMargin = 24.0f;

    // --- 가림 비용이 같을 때 우선할 방향. 자동 회피를 끄면 기존 자리 여유 기준으로 동작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    bool bDetailPreferRight = true;

    // --- 노드 중심 높이에 패널의 어디를 맞출지(0 = 패널 위쪽, 0.5 = 가운데, 1 = 아래쪽).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ClampMax="1", EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    float DetailVerticalAnchor = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode", ToolTip="노드 옆 좌우 후보 중 선택 노드와 가까운 연결 스킬을 덜 가리는 쪽을 자동 선택."))
    bool bDetailAvoidRelatedSkills = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ToolTip="노드 가림 판정에 더하는 여백(UMG 로컬 단위). 기본12."))
    float DetailAvoidancePadding = 12.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ToolTip="연결 거리가 가까운 스킬에 더하는 보호 가중치. 기본8. 높을수록 해당 분기를 우선 비운다."))
    float DetailRelatedWeight = 8.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="1", ToolTip="선택한 노드 자체를 가리지 않도록 하는 보호 가중치. 기본50."))
    float DetailSelectedWeight = 50.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ToolTip="겹치지 않아도 관련 노드가 적은 방향을 고르는 근접 비용. 기본0.1."))
    float DetailProximityWeight = 0.1f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ToolTip="같은 노드를 보는 동안 반대쪽 비용이 이 값 이상 낮아져야 방향 변경. 시점 이동 중 좌우 떨림 방지. 기본0.25."))
    float DetailSideSwitchThreshold = 0.25f;

    // ===== 사운드(사운드 태그 또는 사운드 에셋) =====
    // --- 스킬창을 열 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound")
    FTerSkillUISound OpenSound;

    // --- 닫기를 시작할 때(닫기 애니메이션 시작 시점).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound")
    FTerSkillUISound CloseSound;

    // --- 습득에 성공했을 때(길게 누르기 완료 직후).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound")
    FTerSkillUISound LearnSuccessSound;

    // --- 습득이 거절됐을 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound")
    FTerSkillUISound LearnFailSound;

    // ===== 보유 재화 표시(NuxText) =====
    // --- {0} = 보유 N.U.X.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Currency")
    FText NuxFormat = NSLOCTEXT("TerSkillScreen", "NuxFormat", "{0}");

    // --- 로고의 원근과 이동 조절 -----------------------------
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Logo Projection", meta=(ClampMin="0", ClampMax="1", ToolTip="0은 원래 2D 배치, 1은 배경 링과 동일한 투영입니다. 기본 1."))
    float LogoProjectionStrength = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Logo Projection", meta=(ToolTip="Idle 기준 ViewCenter의 가로/세로 이동 배율입니다. 기본 (1,1), 0은 해당 축 ViewCenter 이동을 고정합니다. 줌과 카메라 시점은 배경을 따릅니다."))
    FVector2D LogoProjectionMovementScale = FVector2D(1.0f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Logo Projection", meta=(ToolTip="투영 평면의 원본 위젯 픽셀 기준 위치 보정입니다. 기본 (0,0)."))
    FVector2D LogoProjectionOffset = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Logo Projection", meta=(ClampMin="1", ToolTip="고정할 배경 링 번호입니다. RingCount 범위로 제한합니다. 기본 4."))
    int32 LogoProjectionRingIndex = 4;

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Logo Projection", meta=(ToolTip="로고 WBP 내부에서 원형 장식만 담은 RetainerBox 이름입니다."))
    FName LogoProjectionRetainerName = TEXT("ProjectedLayers");

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Logo Projection", meta=(ToolTip="크기와 중심을 읽을 기준 원 Image 이름입니다. Radius/LayerSize 파라미터가 있는 머티리얼을 사용합니다."))
    FName LogoReferenceRingName = TEXT("Ring_OuterBand");

    // ===== 원근 배경(Background_Grid, M_UI_TunnelPerspective) ======================================
    // --- 머티리얼 인스턴스의 값이 Idle(전체 보기) 때 모습이다. 원 중심·영역 선이 노드와 맞도록 Idle에서 맞춰 둔다.
    // --- 켜면 배경 2D 화면(ViewZoom·ViewCenter)이 트리와 같은 배율·이동으로 움직여, 영역 선이 늘 같은 노드를 감싼다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Background Parallax")
    bool bLockBackgroundToTree = true;

    // --- 트리 배율이 2배가 될 때마다 카메라가 터널 안쪽으로 들어가는 거리(CameraDepth). 0이 아니면 링 위치가 노드와 어긋난다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Background Parallax")
    float BackgroundZoomDolly = 0.0f;

    // --- 트리 시점이 Idle 화면 하나만큼 옮겨 갈 때 눈 위치(EyeHorizontal, EyeHeight)가 따라가는 양. 음수면 반대로 간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Background Parallax")
    FVector2D BackgroundPanEye = FVector2D(0.4f, 0.4f);

    // ===== 열기·닫기 전환(WBP Class Defaults > Skill UI > Open Transition에서 조정) ===================
    // --- 시간은 화면을 연 순간부터의 초. 모든 단계는 화면 하단 중앙에서 퍼진다.
    // --- 각 단계의 Curve(선택): 시간 0~1 진행도를 커브 값으로 바꿔 쓴다(가로 0~1 → 세로 값). 비우면 기본 곡선(바탕은 ease-out, 나머지는 등속).
    // --- 기본 순서: 1 육각 유리 → 2 그리드 선 → 3 그리드 점. 닫을 때는 같은 과정을 Close Speed 배속으로 거꾸로 재생한 뒤 닫는다.
    // --- 1. 육각 유리 전환(HexTransition, M_UI_SkillHexTransition): 칸이 퍼져 배경을 채우고 그대로 남는다(그리드 아래 배경 층).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="1. Hex Delay", ClampMin="0", Units="s"))
    float HexDelay = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="1. Hex Duration", ClampMin="0", Units="s"))
    float HexDuration = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="1. Hex Curve"))
    TObjectPtr<UCurveFloat> HexCurve;

    // --- 2. Background_Grid의 LineProgress 0→1(선이 퍼진다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="2. Grid Line Delay", ClampMin="0", Units="s"))
    float LineDelay = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="2. Grid Line Duration", ClampMin="0", Units="s"))
    float LineDuration = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="2. Grid Line Curve"))
    TObjectPtr<UCurveFloat> LineCurve;

    // --- 3. Background_Grid의 DotProgress 0→1(점이 퍼지며 커진다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Delay", ClampMin="0", Units="s"))
    float DotDelay = 1.6f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Duration", ClampMin="0", Units="s"))
    float DotDuration = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Curve"))
    TObjectPtr<UCurveFloat> DotCurve;

    // --- 점이 퍼지는 동안 불투명도(DotOpacity). 점만 완성 후 Blink Duration/Count/Low로 깜빡이고 원근 라인은 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Progress Opacity", ClampMin="0", ClampMax="1"))
    float DotProgressOpacity = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Blink Duration", ClampMin="0", Units="s"))
    float DotBlinkDuration = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Blink Count", ClampMin="0"))
    int32 DotBlinkCount = 2;

    // --- 깜빡임 사이 가장 어두울 때 불투명도.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="3. Grid Dot Blink Low", ClampMin="0", ClampMax="1"))
    float DotBlinkLow = 0.15f;

    // --- Background_Base(MI_BG_Skill): 육각 전환이 다 채워진 뒤(1. Hex Delay + Duration) Base Delay만큼 기다렸다가
    // --- Base Duration 동안 그 위로 서서히 나타난다(커브가 없으면 부드러운 S자). 다 나타나면 육각 이미지는 접는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Base Delay (after Hex)", ClampMin="0", Units="s"))
    float BaseDelay = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Base Duration", ClampMin="0", Units="s"))
    float BaseDuration = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Base Curve"))
    TObjectPtr<UCurveFloat> BaseCurve;

    // --- 트리·설명창 등 내용(ViewportOverlay)이 나타난다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Content Delay", ClampMin="0", Units="s"))
    float ContentDelay = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Content Duration", ClampMin="0", Units="s"))
    float ContentDuration = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Content Curve"))
    TObjectPtr<UCurveFloat> ContentCurve;

    // --- 닫을 때 거꾸로 재생하는 배속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(DisplayName="Close Speed", ClampMin="0.1"))
    float CloseSpeed = 1.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Open Transition", meta=(ClampMin="0", ClampMax="1", ToolTip="헥사 머티리얼 Progress가 이 값일 때 배경 opacity0, Progress1에서 opacity1. 기본0.85."))
    float BackdropFadeStartProgress = 0.85f;

    // --- 배경 WBP 내부 연결: 이름은 디자이너 구조에 맞춰 변경할 수 있다.
    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Backdrop")
    FName BackdropBackgroundName = TEXT("Background");

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Backdrop")
    FName RingGroupContainerName = TEXT("RingArtwork");

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Backdrop")
    TArray<FName> BackdropLineNames = {TEXT("Grid_Fine"), TEXT("Grid_Main")};

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Backdrop")
    TArray<FName> BackdropDotNames = {TEXT("Overlay_9")};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ClampMin="0", Units="s", ToolTip="헥사 Progress1로 배경 면이 완성된 뒤 링 등장까지의 지연(초)."))
    float RingRevealDelay = 0.05f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ClampMin="0", Units="s", ToolTip="WBP의 링 그룹 순서에 따라 각 그룹 시작을 늦추는 간격(초)."))
    float RingRevealStagger = 0.08f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ToolTip="켜면 화면을 열 때 링 그룹의 기본 시작 순서를 섞어 비순차 블링크한다. 이름별 Overrides는 그대로 우선 적용."))
    bool bRandomizeRingRevealOrder = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ClampMin="0", Units="s"))
    float RingRevealDuration = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ClampMin="0"))
    int32 RingRevealBlinkCount = 3;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ClampMin="0", ClampMax="1"))
    float RingRevealBlinkLow = 0.05f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Ring Entrance", meta=(ToolTip="비우면 RingArtwork 직접 자식 순서와 기본 간격을 사용. 지정한 이름의 그룹만 개별 시간/블링크 횟수로 덮어쓴다."))
    TArray<FTerSkillRingReveal> RingRevealOverrides;

    UPROPERTY(EditDefaultsOnly, Category="Skill UI|Learn Spin")
    FName LearnSpinImageName = TEXT("Arc_Progress_Cyan");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Learn Spin", meta=(ClampMin="0.01", Units="s", ToolTip="습득 직후 빠른 회전을 끝낼 시간(초). 이후 머티리얼 기본 회전으로 복귀."))
    float LearnSpinDuration = 1.2f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Learn Spin", meta=(ClampMin="0", ToolTip="빠른 회전 구간의 전체 회전 수. 기본4. 기본 느린 회전분을 보정해 지정 횟수만큼 회전한다."))
    float LearnSpinTurns = 4.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill UI|Learn Spin", meta=(ToolTip="X=정규화 시간0~1, Y=0 이상인 상대 각속도. 면적을 정규화하여 지정 회전 수를 유지. 비우면 빠르게 시작해 감속. 위젯 생성 때 비동기 로드."))
    TSoftObjectPtr<UCurveFloat> LearnSpinSpeedCurve;

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeOnInitialized() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual void NativeOnActivated() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
    virtual FReply NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual void NativeOnDeactivated() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

    // --- 트리 시점을 따라 원근이 바뀌는 배경(M_UI_TunnelPerspective 계열 머티리얼).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> Background_Grid;

    // --- 로고 그룹을 배경의 링 평면으로 투영하는 WBP RetainerBox. 내부 레이아웃은 WBP가 소유한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<URetainerBox> LogoProjection;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> DetailBox;

    // --- Node Offset 배치에서 통째로 옮기는 설명창 레이어(DetailBox를 담는다). 부모(ViewportOverlay) 밖으로는 나가지 않는다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> SkillDetailOverlay;

    // --- 마우스용 닫기 버튼. 패드 포커스는 트리에 남도록 포커스를 받지 않는다(패드는 B로 닫는다).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> CloseButton;

    // --- 보유 N.U.X 표시(선택 사항). Nux Format으로 채운다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> NuxText;

    // --- 열기·닫기 전환에 쓰는 위젯(선택 사항). 없으면 그 단계만 건너뛴다.
    // --- 화면 맨 위를 덮는 육각 유리 전환 이미지(M_UI_SkillHexTransition 계열).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> HexTransition;

    // --- 참조 WBP의 Background가 없을 때 사용하는 기존 바탕(MI_BG_Skill).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> Background_Base;

    // --- 나중에 나타나는 내용 영역(트리·설명창·닫기 버튼).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> ViewportOverlay;

    // ===== 애니메이션(선택 사항): WBP에서 아래 이름으로 위젯 애니메이션을 만들면 자동 연결된다 =====
    // --- 설명창이 나타날 때(Focus 진입) 재생한다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Screen|Animation")
    TObjectPtr<UWidgetAnimation> DetailShowAnim;

    // --- 설명창이 사라질 때(Idle 복귀) 재생하고, 끝나면 설명창을 숨긴다. 없으면 바로 숨긴다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Screen|Animation")
    TObjectPtr<UWidgetAnimation> DetailHideAnim;

    // --- 설명창 표시가 바뀌었다(애니메이션 시작 시점). 추가 연출은 BP에서 처리한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Screen|Animation")
    void OnDetailVisibilityChanged(bool bShown);

    // --- 닫기 애니메이션이 시작됐다(아직 닫히지 않음).
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Screen|Animation")
    void OnCloseStarted();

    // --- 습득에 성공했다. 연출·사운드는 BP에서 처리한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Screen")
    void OnSkillLearned(UTerSkillNodeWidget* Node);


    // --- 습득이 거절됐다. Error는 스킬 컴포넌트가 돌려준 사유다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Screen")
    void OnSkillLearnFailed(UTerSkillNodeWidget* Node, const FString& Error);

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTerSkillTreeWidget> SkillTree;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTerSkillDetailWidget> SkillDetail;

private:
    // --- 닫기 버튼: 상태와 상관없이 닫는다.
    UFUNCTION()
    void CloseScreen();

    UFUNCTION()
    void HandleNodeSelected(UTerSkillNodeWidget* Node);

    UFUNCTION()
    void HandleNodePressed(UTerSkillNodeWidget* Node);

    UFUNCTION()
    void HandleNodeReleased(UTerSkillNodeWidget* Node);

    UFUNCTION()
    void HandleLineReachedNode(UTerSkillNodeWidget* Node);

    UFUNCTION()
    void HandleLearnRequested(UTerSkillNodeWidget* Node);

    void HandleGuideChanged(FGameplayTag Channel, const FTerUIGuideChangedMessage& Message);
    void RefreshGuideHighlights();

    UFUNCTION()
    void HandleHoldProgressChanged(UTerSkillNodeWidget* Node, float Progress);

    UFUNCTION()
    void HandleNuxChanged(int32 OldNux, int32 NewNux);

    void RefreshNuxText();
    // --- Node Offset이면 SkillDetailOverlay를 옮기고, 그 밖의 방식은 DetailBox가 CanvasPanel 슬롯일 때 옮긴다.
    void UpdateDetailPlacement();
    FVector2D FindDetailFollowPosition(const FGeometry& LayerGeometry, const FVector2D& PanelSize,
        const FVector2D& NodeMin, const FVector2D& NodeMax);
    TWeakObjectPtr<UTerSkillNodeWidget> DetailSideNode;
    bool bDetailOnRight = true;

    FVector2D LastDetailPosition = FVector2D(TNumericLimits<float>::Max());

    // --- 트리 시점이 바뀌었으면 Background_Grid 머티리얼의 확대·카메라 값을 갱신한다.
    void UpdateBackgroundParallax();
    void UpdateLogoProjection();
    TWeakObjectPtr<UMaterialInstanceDynamic> LogoProjectionMID;
    TArray<float> AppliedLogoProjectionValues;
    TWeakObjectPtr<UUserWidget> LogoArtworkCache;
    TWeakObjectPtr<URetainerBox> LogoProjectedLayersCache;
    TWeakObjectPtr<UImage> LogoRingImageCache;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BackgroundMID;
    // --- 머티리얼 인스턴스에 들어 있던 Idle 기준 값.
    float BaseViewZoom = 1.0f;
    FVector2D BaseViewCenter = FVector2D(0.5f, 0.5f);
    float BaseCameraDepth = 0.0f;
    float BaseEyeHorizontal = 0.0f;
    float BaseEyeHeight = 0.0f;
    FVector2D LastBackgroundShift = FVector2D(TNumericLimits<float>::Max());
    float LastBackgroundZoomRatio = -1.0f;
    FVector2D LastBackgroundCenter = FVector2D(TNumericLimits<float>::Max());

    // --- 닫기 전환 재생 중. 이 동안 입력을 막고, 끝나면 DeactivateWidget한다.
    bool bClosing = false;
    bool bTreeExitStarted = false;
    float CloseContentOpacity = 1.0f;
    // --- 설명창이 보이는(또는 나타나는 중인) 상태. 숨김 애니메이션 중에는 false다.
    bool bDetailShown = false;

    // --- 열기·닫기 전환 진행. 열 때는 0에서 늘고, 닫을 때는 줄어 0이 되면 닫는다.
    bool bTransitionPlaying = false;
    float TransitionTime = 0.0f;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> HexMID;
    struct FBackdropRevealRuntime
    {
        TWeakObjectPtr<UWidget> Widget;
        float OriginalOpacity = 1.0f;
        float Delay = 0.0f;
        float Duration = 0.0f;
        int32 BlinkCount = 0;
    };
    TArray<FBackdropRevealRuntime> RingRevealWidgets;
    TArray<FBackdropRevealRuntime> BackdropLines;
    TArray<FBackdropRevealRuntime> BackdropDots;
    TWeakObjectPtr<UWidget> BackdropBackground;
    TWeakObjectPtr<UWidget> BackdropRingProjection;
    float BackdropRingOriginalOpacity = 1.0f;
    TWeakObjectPtr<UImage> LearnSpinImage;
    float BackdropOriginalOpacity = 1.0f;
    float BackdropGridOriginalOpacity = 1.0f;
    float BackdropLegacyOriginalOpacity = 1.0f;
    bool bBackdropInitialized = false;
    float SpinOriginalAngle = 0.0f;
    float SpinOffset = 0.0f;
    float SpinStartOffset = 0.0f;
    float SpinBaseSpeed = 0.0f;
    float SpinElapsed = 0.0f;
    float ActiveSpinDuration = 0.0f;
    float ActiveSpinTurns = 0.0f;
    bool bLearnSpinPlaying = false;
    TArray<float> SpinIntegral;
    TSharedPtr<FStreamableHandle> LearnSpinCurveLoadHandle;
    void InitializeBackdrop();
    void RestoreBackdrop();
    void ApplyBackdropEntrance(float Time, float BaseAlpha);
    void StartLearnSpin();
    void TickLearnSpin(float DeltaTime);
    float GetBackdropBaseEnd() const;
    float GetBackdropLineStart() const;
    float GetBackdropDotStart() const;
    float GetBackdropGridEnd() const;
    float GetBackdropContentStart() const;
    float GetRingRevealStart() const;
    static float BackdropPhase(float Time, float Delay, float Duration, const UCurveFloat* Curve = nullptr);
    static float BackdropBlink(float Time, float Duration, int32 Count, float Low);
    static void SetBackdropOpacity(UWidget* Widget, float Opacity);
    float GetTransitionLength() const;
    void TickTransition(float DeltaTime);
    void StartTreeExit();
    float GetRingRevealEnd() const;
    void ApplyTransition(float Time);
    // --- Background_Grid의 MID를 만들고 Idle 기준 값을 읽어 둔다. 없으면 null.
    UMaterialInstanceDynamic* GetBackgroundMID();

    UFUNCTION()
    void HandleDetailHideAnimFinished();

    void SetDetailShown(bool bShown);

    // --- 포커스가 화면 밖으로 빠졌으면 선택 노드로 되돌린다(빈 곳 클릭, 뷰포트가 포커스를 가져간 경우).
    void RestoreTreeFocus();

    // --- 스킬 컴포넌트의 변경 알림(외부 습득·초기화·세이브 복원)을 받아 트리와 설명창을 다시 읽는다.
    void HandleSkillsChanged();
    void RefreshFromSkills();
    FDelegateHandle SkillsChangedHandle;
    // --- 이 화면이 직접 습득 중일 때는 알림 대신 습득 연출 경로로 갱신한다.
    FGameplayTag LearningSkillTag;

    // --- 활성 화면에서만 해제를 관찰한다. 키는 IA/IMC로 시작을 판정한 시점에 보존한다.
    TSharedPtr<IInputProcessor> LearnReleaseInputProcessor;
    FGameplayMessageListenerHandle GuideListener;
    FKey ActiveLearnKey;
    int32 ActiveLearnUserIndex = INDEX_NONE;
    void UnregisterLearnReleaseInput();
};
