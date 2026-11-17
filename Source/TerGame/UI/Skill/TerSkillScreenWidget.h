#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillScreenWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UWidgetAnimation;
class USizeBox;
class UTerSkillDetailWidget;
class UTerSkillNodeWidget;
class UTerSkillTreeWidget;

// --- 스킬 화면: 스킬트리와 상세 패널을 묶고, 길게 누르기가 끝나면 스킬 컴포넌트로 습득한다.
// --- 패드: 노드 포커스 = 선택, 노드에서 확인 버튼 길게 누르기 = 습득. 마우스: 노드 클릭 = 선택, 비용 버튼 길게 누르기 = 습득.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSkillScreenWidget : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerSkillScreenWidget(const FObjectInitializer& ObjectInitializer);

    // --- 화면 배경색(Background 이미지).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Look")
    FLinearColor BackgroundColor = FLinearColor(0.006f, 0.008f, 0.011f, 1.0f);

    // --- 상세 패널 폭(DetailBox).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Look", meta=(ClampMin="100"))
    float DetailPanelWidth = 400.0f;

    // ===== 상세 패널 위치(DetailBox가 CanvasPanel 안에 있을 때 적용, Focus 상태에서만 보인다) =====
    // --- Docked: 화면 한쪽에 고정(트리 Follow Anchor를 반대쪽에 두면 선택 노드를 가리지 않는다). Follow Node: 선택 노드 옆.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel")
    ETerSkillDetailPlacement DetailPlacement = ETerSkillDetailPlacement::Docked;

    // --- Docked 위치. 화면 크기 기준 0~1 비율이며 패널의 같은 비율 지점을 맞춘다(1, 0.5 = 오른쪽 가운데).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(EditCondition="DetailPlacement==ETerSkillDetailPlacement::Docked"))
    FVector2D DetailDockAnchor = FVector2D(1.0f, 0.5f);

    // --- Follow Node: 노드와 패널 사이 가로 간격.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    float DetailNodeGap = 24.0f;

    // --- 화면 가장자리와 패널 사이 최소 여백(두 방식 공통).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0"))
    float DetailScreenMargin = 24.0f;

    // --- 켜면 노드 오른쪽을 먼저 쓰고, 자리가 없으면 왼쪽으로 뒤집는다. 끄면 왼쪽 우선이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    bool bDetailPreferRight = true;

    // --- 노드 중심 높이에 패널의 어디를 맞출지(0 = 패널 위쪽, 0.5 = 가운데, 1 = 아래쪽).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Detail Panel", meta=(ClampMin="0", ClampMax="1", EditCondition="DetailPlacement==ETerSkillDetailPlacement::FollowNode"))
    float DetailVerticalAnchor = 0.3f;

    // ===== 사운드(Ter.Sound 태그, 사운드 카탈로그에 등록) =====
    // --- 스킬창을 열 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound", meta=(Categories="Ter.Sound"))
    FGameplayTag OpenSound;

    // --- 닫기를 시작할 때(닫기 애니메이션 시작 시점).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound", meta=(Categories="Ter.Sound"))
    FGameplayTag CloseSound;

    // --- 습득에 성공했을 때(길게 누르기 완료 직후).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound", meta=(Categories="Ter.Sound"))
    FGameplayTag LearnSuccessSound;

    // --- 습득이 거절됐을 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Sound", meta=(Categories="Ter.Sound"))
    FGameplayTag LearnFailSound;

    // ===== 보유 재화 표시(NuxText) =====
    // --- {0} = 보유 N.U.X.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Currency")
    FText NuxFormat = NSLOCTEXT("TerSkillScreen", "NuxFormat", "{0} N.U.X");

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeOnInitialized() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual void NativeOnActivated() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual void NativeOnDeactivated() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> Background;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> DetailBox;

    // --- 마우스용 닫기 버튼. 패드 포커스는 트리에 남도록 포커스를 받지 않는다(패드는 B로 닫는다).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> CloseButton;

    // --- 보유 N.U.X 표시(선택 사항). Nux Format으로 채운다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> NuxText;

    // ===== 애니메이션(선택 사항): WBP에서 아래 이름으로 위젯 애니메이션을 만들면 자동 연결된다 =====
    // --- 스킬창을 열 때 재생한다. 닫기 애니메이션이 바꾼 값을 되돌리도록 모든 트랙의 시작 값을 키로 넣는다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Screen|Animation")
    TObjectPtr<UWidgetAnimation> OpenAnim;

    // --- 닫을 때 재생하고, 끝난 뒤에 실제로 닫는다. 재생 중에는 입력을 막는다. 없으면 바로 닫는다.
    UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnimOptional), Category="Skill Screen|Animation")
    TObjectPtr<UWidgetAnimation> CloseAnim;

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

    // --- 뒤로가기(Esc/B): Focus면 전체 보기로, 전체 보기면 닫는다.
    void HandleBack();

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

    UFUNCTION()
    void HandleNuxChanged(int32 OldNux, int32 NewNux);

    void RefreshNuxText();
    // --- DetailBox가 CanvasPanel 슬롯이면 선택 노드 옆으로 옮긴다.
    void UpdateDetailPlacement();

    FVector2D LastDetailPosition = FVector2D(TNumericLimits<float>::Max());

    // --- 닫기 애니메이션 재생 중. 이 동안 입력을 막고, 끝나면 DeactivateWidget한다.
    bool bClosing = false;
    // --- 설명창이 보이는(또는 나타나는 중인) 상태. 숨김 애니메이션 중에는 false다.
    bool bDetailShown = false;

    UFUNCTION()
    void HandleCloseAnimFinished();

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
    bool bLearningFromScreen = false;
};
