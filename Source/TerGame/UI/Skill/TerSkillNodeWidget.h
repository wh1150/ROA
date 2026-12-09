#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillNodeWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UWidgetAnimation;
class UTexture2D;
class UTerSkillDefinition;
class UTerSkillNodeWidget;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerSkillTraceMiddleDirection : uint8
{
    Auto,
    Horizontal,
    Vertical
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSkillNodeWidgetClicked,
    UTerSkillNodeWidget*, NodeWidget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSkillNodeWidgetEvent,
    UTerSkillNodeWidget*, NodeWidget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSkillNodeWidgetHovered,
    UTerSkillNodeWidget*, NodeWidget, bool, bHovered);

// --- 스킬트리의 노드 1개. WBP_SkillTree 디자이너의 NodeCanvas에 직접 배치하고 디테일에서 태그를 지정한다.
// --- 원형 커버 + 내부 아이콘으로 구성하며, C++은 아이콘과 상태별 색/커버만 적용한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSkillNodeWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 스킬 식별 태그. 습득 판정과 부모-자식 연결이 이 태그로 이뤄진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Skill", meta=(Categories="Ter.Skill"))
    FGameplayTag SkillTag;

    // --- 이 노드를 배워야 열리는 자식 노드의 태그. 첫 번째는 같은 줄, 나머지는 아래 줄로 분기한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Skill", meta=(Categories="Ter.Skill"))
    TArray<FGameplayTag> ChildSkillTags;

    // --- 켜면 처음부터 배운 스킬이다. 게임 시작 시 무료로 지급되며, 트리의 Default Skill Set(스킬 세트 DA)의 Default Skills에 자동 등록된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Skill")
    bool bLearnedByDefault = false;

    // --- 켜면 아직 배우지 않은 노드에 가격(비용 숫자)을 항상 표시한다. 끄면 선택했을 때만 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Price")
    bool bAlwaysShowPrice = true;

    // --- 노드 가격표 문구. {0} = 가격.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Price")
    FText PriceFormat = NSLOCTEXT("TerSkillNode", "PriceFormat", "{0}");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Price")
    FLinearColor PriceColor = FLinearColor::White;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Price")
    FLinearColor PriceUnaffordableColor = FLinearColor(1.0f, 0.32f, 0.04f, 1.0f);

    // --- 트리 Line Style이 Trace일 때 이 노드로 들어오는 선의 꺾이는 위치(0~1).
    // --- 부모에서 출발한 대각선 중 직선 구간 앞에 오는 비율이다. 0이면 직선부터, 1이면 대각선을 다 간 뒤 직선이 온다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Line", meta=(ClampMin="0", ClampMax="1"))
    float LineBend = 0.5f;

    // --- 부모에서 들어오는 Trace의 중간 구간 방향.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Line")
    ETerSkillTraceMiddleDirection TraceMiddleDirection = ETerSkillTraceMiddleDirection::Auto;

    // --- 부모 쪽 연결점의 오프셋. 줌 1 기준이며 +X는 오른쪽, +Y는 아래쪽이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Line")
    FVector2D TraceStartOffset = FVector2D::ZeroVector;

    // --- 이 노드 쪽 연결점의 오프셋. 시작점과 같은 좌표계를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|4. Line")
    FVector2D TraceEndOffset = FVector2D::ZeroVector;

    // --- 이 노드를 선택했을 때 설명창(SkillDetailOverlay) 위치. 노드 중심에서 설명창 왼쪽 위 모서리까지의 거리다.
    // --- 화면 Detail Placement가 Node Offset일 때 쓰며, 설명창은 ViewportOverlay 밖으로 나가지 않게 밀려 들어온다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|5. Detail")
    FVector2D DetailOffset = FVector2D(60.0f, -60.0f);

    // --- 습득 연출로 상태가 바뀔 때 프레임·테두리·아이콘 색이 바뀌는 시간(초). 0이면 즉시 바뀐다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. FX", meta=(ClampMin="0", Units="s"))
    float StateBlendDuration = 0.35f;

    // --- SkillTag로 찾은 스킬 정의(아이콘·이름·설명·가격). 트리 위젯이 지정하며, 정의가 없으면 null이다.
    UFUNCTION(BlueprintPure, Category="Skill Node")
    const UTerSkillDefinition* GetSkillDefinition() const { return SkillDefinition; }

    // --- 정의를 지정하고 아이콘을 갱신한다. IconImage 브러시가 머티리얼이면 Icon 텍스처 파라미터로 넣는다.
    void SetSkillDefinition(const UTerSkillDefinition* Definition);

    // --- bBlend면 색을 State Blend Duration 동안 이전 색에서 새 색으로 바꾼다(습득 연출용).
    void ApplyState(ETerSkillNodeState InState, const FTerSkillNodeStyle& Style, bool bBlend = false);
    void SetGuideHighlighted(bool bHighlighted);

    // --- 습득 연출에서 NewState로 바뀌는 노드의 애니메이션(Learn/Unlock Anim)을 재생한다. 트리가 선 진행도에 맞춰 호출한다.
    void PlayStateArrivalAnimation(ETerSkillNodeState NewState);

    // --- 노드의 카테고리 색. 트리 위젯이 스킬 태그로 지정하며, 상태 스타일 옵션에 따라 테두리·아이콘에 쓰인다.
    void SetCategoryColor(const FLinearColor& Color);

    // --- 카테고리 색이 없으면 흰색이다. 상세 패널 아이콘 색 등에 쓴다.
    UFUNCTION(BlueprintPure, Category="Skill Node")
    FLinearColor GetCategoryColor() const { return CategoryColor.Get(FLinearColor::White); }

    bool HasCategoryColor() const { return CategoryColor.IsSet(); }

    UFUNCTION(BlueprintPure, Category="Skill Node")
    ETerSkillNodeState GetState() const { return State; }

    // --- 선택 링(SelectionRing)을 켜고 끈다. 같은 값이면 무시한다.
    void SetSelected(bool bInSelected);

    // --- 선택 표시 색(후광 머티리얼의 Color, 링 테두리). 트리가 지정한다.
    void SetSelectionColor(const FLinearColor& Color);

    UFUNCTION(BlueprintPure, Category="Skill Node")
    bool IsSelected() const { return bSelected; }

    // --- 패드/키보드 포커스를 받는 실제 버튼. 트리 위젯이 탐색 규칙을 이 버튼에 지정한다.
    UWidget* GetNavigationFocusTarget() const;

    // --- 이미지에 스킬 아이콘을 넣는다. 브러시가 머티리얼이면 Icon 텍스처 파라미터로 넣고, 없으면 숨긴다.
    static void ApplyIcon(UImage* Image, UTexture2D* Icon);
    static void ApplyIcon(UImage* Image, const TSoftObjectPtr<UTexture2D>& Icon, TSharedPtr<FStreamableHandle>& LoadHandle);

    // --- 미습득 슬롯: 개방 여부와 구매 가능 여부의 색은 각각 따로 판정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node|Availability", meta=(ToolTip="개방된 미습득 슬롯의 테두리 색. 기본 흰색."))
    FLinearColor UnlockedOutlineColor = FLinearColor::White;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node|Availability", meta=(ToolTip="개방되어 있고 효과 연결 및 재화 조건을 충족한 슬롯의 아이콘 색. 기본 흰색."))
    FLinearColor PurchasableIconColor = FLinearColor::White;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node|Availability", meta=(ToolTip="잠긴 슬롯의 테두리와 구매 불가능한 미습득 아이콘 색. 기본 진한 회색."))
    FLinearColor UnavailableColor = FLinearColor(0.12f, 0.12f, 0.12f, 1.0f);

    UPROPERTY(BlueprintAssignable, Category="Skill Node")
    FTerSkillNodeWidgetClicked OnNodeClicked;

    UPROPERTY(BlueprintAssignable, Category="Skill Node")
    FTerSkillNodeWidgetHovered OnNodeHovered;

    // --- 패드/키보드 포커스를 받았다(마우스 클릭도 포커스를 준다). 트리가 이 노드를 선택한다.
    UPROPERTY(BlueprintAssignable, Category="Skill Node")
    FTerSkillNodeWidgetEvent OnNodeFocused;

    // --- 노드 버튼을 누르기 시작/뗐다. 패드 확인 버튼 길게 누르기 습득에 쓴다.
    UPROPERTY(BlueprintAssignable, Category="Skill Node")
    FTerSkillNodeWidgetEvent OnNodePressed;

    UPROPERTY(BlueprintAssignable, Category="Skill Node")
    FTerSkillNodeWidgetEvent OnNodeReleased;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    bool TickColorBlend(float DeltaTime);
    FTSTicker::FDelegateHandle ColorBlendTicker;
    virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
    virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;

    // --- 상태가 바뀌었을 때만 호출된다. 추가 연출은 BP에서 처리한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Node")
    void OnStateChanged(ETerSkillNodeState NewState);

    UFUNCTION(BlueprintImplementableEvent, Category="UI Guide")
    void OnGuideHighlightChanged(bool bHighlighted);

    // --- 패드/키보드 포커스 표시용.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Node")
    void OnFocusChanged(bool bFocused);

    // --- 선택이 바뀌었을 때 호출된다. 선택 링 연출을 추가하려면 BP에서 처리한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Node")
    void OnSelectedChanged(bool bIsSelected);

    // --- 선택 표시 링(선택 사항, 이전 방식). 있으면 선택 시 보이고 아니면 숨긴다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> SelectionRing;

    // --- 선택 시 노드 뒤에 깔리는 후광(선택 사항). 브러시에 M_UI_SkillFocusHalo처럼 Color 파라미터가 있는 머티리얼을 지정한다.
    // --- 크기는 WBP 슬롯 여백으로 정한다(음수 여백만큼 노드 밖으로 커진다). 세부 모양은 머티리얼 인스턴스 파라미터로 조절한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> FocusHalo;

    // ===== 애니메이션(선택 사항): WBP에서 아래 이름으로 위젯 애니메이션을 만들면 자동 연결된다 =====
    // --- 선택(패드·키보드 이동, 클릭) 시 정방향, 해제 시 역방향으로 재생한다. 재생 중 바뀌면 그 자리에서 방향만 바꾼다.
    // --- 있으면 Focus Halo를 항상 켜 두고 보이기·숨기기를 이 애니메이션에 맡긴다(예: Focus Halo 투명도 0 → 1).
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Node|Animation")
    TObjectPtr<UWidgetAnimation> SelectAnim;

    // --- 습득 연출로 선이 닿아 '배울 수 있음'이 될 때 한 번 재생한다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Node|Animation")
    TObjectPtr<UWidgetAnimation> UnlockAnim;

    // --- 습득 연출로 선이 닿아 '배움'이 될 때 한 번 재생한다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Node|Animation")
    TObjectPtr<UWidgetAnimation> LearnAnim;

    // --- 선택 시 노드 위에 뜨는 가격표(선택 사항). 아직 배우지 않은 스킬을 선택했을 때만 보인다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> PriceTag;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> PriceText;

    // --- 노드 전체 클릭 영역.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UButton> NodeButton;

    // --- 원형 커버. 상태 스타일의 CoverBrush/CoverTint를 받는다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UImage> CoverImage;

    // --- 커버 안쪽 아이콘. 스킬 정의의 Icon을 받으며, 원형으로 자르려면 브러시에 M_UI_SkillIcon 같은 마스크 머티리얼을 지정한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UImage> IconImage;

private:
    bool CanPurchase() const;

    UFUNCTION()
    void HandleClicked();

    UFUNCTION()
    void HandleHovered();

    UFUNCTION()
    void HandleUnhovered();

    // --- 가격표 표시 여부·문구·색을 현재 선택/상태/잔액에 맞춘다.
    void UpdatePriceTag();

    UFUNCTION()
    void HandleNuxChanged(int32 OldNux, int32 NewNux);

    UFUNCTION()
    void HandlePressed();

    UFUNCTION()
    void HandleReleased();

    // --- 현재 상태 스타일과 카테고리 색으로 목표 색을 정한다. bBlend면 지금 보이는 색에서 천천히 바뀐다.
    void ApplyColors(bool bBlend = false);
    // --- 지금 보이는 색(Shown*)을 아이콘·프레임에 반영한다.
    void PushColors();
    void PushSelectionColors();
    FLinearColor SelectionEffectColor = FLinearColor::White;

    UPROPERTY(Transient)
    TObjectPtr<const UTerSkillDefinition> SkillDefinition;

    TOptional<FLinearColor> CategoryColor;
    // --- 커버 브러시에 원래 지정된 외곽선 색. 카테고리 색이 없을 때 쓴다.
    TOptional<FLinearColor> BaseOutlineColor;
    FTerSkillNodeStyle CurrentStyle;

    ETerSkillNodeState State = ETerSkillNodeState::Locked;
    bool bHasState = false;
    bool bSelected = false;
    bool bGuideHighlighted = false;
    TSharedPtr<FStreamableHandle> IconLoadHandle;

    // --- 색 전환: From → Target으로 Shown을 보간한다.
    FLinearColor ShownIcon = FLinearColor::White, ShownFill = FLinearColor::Black, ShownOutline = FLinearColor::White;
    FLinearColor FromIcon, FromFill, FromOutline;
    FLinearColor TargetIcon, TargetFill, TargetOutline;
    float BlendElapsed = 0.0f;
    bool bBlending = false;
    bool bHasShownColors = false;
};
