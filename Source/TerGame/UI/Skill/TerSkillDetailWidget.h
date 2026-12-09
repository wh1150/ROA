#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillDetailWidget.generated.h"

class UCurveFloat;
class UButton;
class UCommonRichTextBlock;
class UImage;
class UProgressBar;
class UTerUIPanelFrame;
class UTextBlock;
class UTerSkillDetailViewModel;
class UTerSkillNodeWidget;
struct FStreamableHandle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSkillDetailLearnRequested, UTerSkillNodeWidget*, Node);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSkillDetailHoldChanged, UTerSkillNodeWidget*, Node, float, Progress);

// --- 선택한 스킬의 상세 패널(View): 아이콘, 이름, 설명, 비용(= 배우기 버튼).
// --- 표시 데이터는 ViewModel(UTerSkillDetailViewModel)에 모으고, 아래 BindWidget들은 ViewModel 변경을 구독해 갱신한다.
// --- 추가 표시는 WBP에서 ViewModel을 MVVM 바인딩해도 된다(OnSkillViewModelChanged에서 Manual 소스로 주입).
// --- 비용 버튼(마우스) 또는 트리 노드(패드 확인 버튼)를 Hold Duration 동안 누르고 있으면 OnLearnRequested를 보낸다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSkillDetailWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 표시할 노드를 바꾼다. null이면 비운다. 진행 중이던 길게 누르기는 취소된다.
    UFUNCTION(BlueprintCallable, Category="Skill Detail")
    void SetSkill(UTerSkillNodeWidget* Node);

    // --- 같은 노드를 다시 읽는다(습득 후 상태 갱신).
    UFUNCTION(BlueprintCallable, Category="Skill Detail")
    void Refresh();

    UFUNCTION(BlueprintPure, Category="Skill Detail")
    UTerSkillNodeWidget* GetSkillNode() const { return SkillNode; }

    // --- 지금 배울 수 있는지: 배울 수 있음 상태이고 효과(GE)가 연결됐으며 N.U.X가 충분하고, 휴식 메뉴에서 열린 화면이다.
    UFUNCTION(BlueprintPure, Category="Skill Detail")
    bool CanLearn() const;

    // --- 길게 누르기 시작/중단. 비용 버튼은 자동으로 연결되며, 패드는 화면 위젯이 트리 노드 누름을 연결한다.
    UFUNCTION(BlueprintCallable, Category="Skill Detail")
    void BeginHold();

    UFUNCTION(BlueprintCallable, Category="Skill Detail")
    void EndHold();

    void PlayLearnHintCompletion();

    // --- 화면/대상 전환 때 복귀 연출 없이 홀드 상태를 즉시 정리한다.
    void ResetHold();

    // --- 이 시간(초) 동안 계속 누르면 습득을 요청한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn", meta=(ClampMin="0.05", Units="s"))
    float HoldDuration = 0.8f;

    // --- 홀드 취소 후 현재 진행값에서 0까지 돌아가는 시간과 커브. 커브 X/Y는 0~1 진행이며 끝점은 고정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn", meta=(ClampMin="0", Units="s", ToolTip="홀드 해제 시 연결선과 KeyHint가 0으로 복귀하는 시간(초). 0이면 즉시 초기화. 기본 0.25초."))
    float HoldReturnDuration = 0.25f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill UI|1. Learn", meta=(ToolTip="복귀 시간 0~1을 복귀 비율 0~1로 바꾸는 커브. 위젯 생성 때 비동기 로드하며 비어 있거나 준비 전이면 부드러운 S자 보간."))
    TSoftObjectPtr<UCurveFloat> HoldReturnCurve;

    // --- 습득 성공 후 키 힌트가 깜빡이는 시간이다. 0이면 즉시 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn", meta=(ClampMin="0", Units="s"))
    float LearnHintBlinkDuration = 0.24f;

    // --- 습득 성공 후 키 힌트가 깜빡이는 횟수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn", meta=(ClampMin="1"))
    int32 LearnHintBlinkCount = 3;

    // --- 길게 누르기를 시작할 때 / 다 채우기 전에 손을 뗐을 때(사운드 태그 또는 사운드 에셋).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn")
    FTerSkillUISound HoldStartSound;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|1. Learn")
    FTerSkillUISound HoldCancelSound;

    // --- 길게 누르기 진행 바(HoldProgress) 색.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Look")
    FLinearColor HoldFillColor = FLinearColor(1.0f, 0.82f, 0.25f, 0.55f);

    // --- 비용 글자 색: 살 수 있을 때 / N.U.X가 부족할 때.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Look")
    FLinearColor CostColor = FLinearColor::White;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Look")
    FLinearColor CostUnaffordableColor = FLinearColor(1.0f, 0.32f, 0.04f, 1.0f);

    // --- 아이콘 크기.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|2. Look", meta=(ClampMin="16"))
    float IconSize = 128.0f;

    // --- 버튼 위 가격 문구(PriceText). {0} = 가격. 화폐 표시는 옆의 PriceIcon이 맡는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText CostFormat = NSLOCTEXT("TerSkillDetail", "CostFormat", "{0}");

    // --- 이미 배운 스킬의 가격 자리 문구(PriceText). 화폐 아이콘은 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText LearnedPriceText = NSLOCTEXT("TerSkillDetail", "LearnedPriceText", "습득");

    // --- 배울 수 있을 때 버튼 문구.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText LearnText = NSLOCTEXT("TerSkillDetail", "Learn", "습득하기");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText LearnedText = NSLOCTEXT("TerSkillDetail", "Learned", "습득 완료");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText LockedText = NSLOCTEXT("TerSkillDetail", "Locked", "잠김");

    // --- 배울 수 있음 상태지만 효과가 아직 연결되지 않은 스킬.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText NotReadyText = NSLOCTEXT("TerSkillDetail", "NotReady", "준비 중");

    // --- 배울 수 있는 스킬을 휴식처 밖(일시정지 메뉴)에서 볼 때 버튼 문구. 이때는 확인만 가능하다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|3. Text")
    FText RestOnlyText = NSLOCTEXT("TerSkillDetail", "RestOnly", "휴식처에서 습득");

    // --- 길게 누르기를 다 채웠다. 실제 습득은 받는 쪽(스킬 화면)이 처리한다.
    UPROPERTY(BlueprintAssignable, Category="Skill Detail")
    FTerSkillDetailLearnRequested OnLearnRequested;

    // --- KeyHint와 같은 홀드/복귀 진행값. 화면은 이를 해당 노드의 연결선에 전달한다.
    UPROPERTY(BlueprintAssignable, Category="Skill Detail")
    FTerSkillDetailHoldChanged OnHoldProgressChanged;

    // --- 설명창 표시 모델. 위젯이 만들고 소유한다.
    UPROPERTY(Transient, BlueprintReadOnly, Category="Skill Detail|ViewModel")
    TObjectPtr<UTerSkillDetailViewModel> ViewModel;

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // --- 내용이 바뀐 뒤 호출된다. 추가 연출은 BP에서 처리한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Detail")
    void OnSkillChanged(UTerSkillNodeWidget* Node, ETerSkillNodeState State, bool bCanLearn);

    // --- 길게 누르기 진행도(0~1). 0은 취소·초기화다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Detail")
    void OnHoldProgress(float Progress);

    // --- ViewModel을 만든 직후 호출된다. WBP에서 MVVM 바인딩을 쓰면 여기서 Manual ViewModel 소스로 넣는다.
    UFUNCTION(BlueprintImplementableEvent, Category="Skill Detail|ViewModel")
    void OnSkillViewModelChanged(UTerSkillDetailViewModel* Model);

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UImage> IconImage;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTextBlock> NameText;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UCommonRichTextBlock> DescriptionText;

    // --- 설명 위 입력 안내(선택 사항). 키 힌트 데코레이터를 넣은 리치 텍스트. 내용이 없으면 접는다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UCommonRichTextBlock> KeyHintText;

    // --- 키 힌트가 없을 때 여백까지 접는 상위 레이아웃.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> SkillKeyHintLayout;

    // --- 배우기 버튼(선택 사항). 있으면 마우스로 길게 눌러 습득한다. 없으면 키보드(Learn Key)·패드로만 습득한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> CostButton;

    // --- 버튼 글자(선택 사항): 습득하기 / 습득 완료 / 잠김 / 준비 중.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> CostText;

    // --- 버튼 위 가격(선택 사항). 이미 배운 스킬이면 숨긴다. N.U.X가 부족하면 Cost Unaffordable Color.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> PriceText;

    // --- 가격 옆 화폐 아이콘(선택 사항). PriceText와 같이 보이고 숨으며 같은 색(살 수 있음/부족)을 따른다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> PriceIcon;

    // --- 길게 누르기 진행 표시(선택 사항).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UProgressBar> HoldProgress;

    // --- 길게 눌러 습득 안내(선택 사항, 예: WBP_KeyHint Confirm). 지금 배울 수 있을 때만 보인다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> LearnHint;

    // --- 공용 패널 프레임(선택 사항, 예: WBP_Detail_Frame). 있으면 이름이 Panel Content Name인 위젯을 프레임 콘텐츠 슬롯으로 옮기고,
    // --- 원래 부모(예: PanelBorder)는 접는다. 프레임은 보일 때마다 자체 등장 연출을 재생한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTerUIPanelFrame> DetailFrame;

    // --- Detail Frame 안으로 옮길 콘텐츠 위젯 이름.
    UPROPERTY(EditDefaultsOnly, Category="Skill UI|2. Look")
    FName PanelContentName = TEXT("Content");


private:
    void HandleDetailSelection(FGameplayTag Channel, const FTerSkillDetailSelectionMessage& Message);

    FGameplayMessageListenerHandle DetailSelectionListener;

    UFUNCTION()
    void HandleCostPressed();

    UFUNCTION()
    void HandleCostReleased();

    UFUNCTION()
    void HandleNuxChanged(int32 OldNux, int32 NewNux);

    // --- 이 스킬의 가격을 낼 수 있는지. 가격이 0이면 항상 true.
    bool CanAffordSkill() const;
    // --- 휴식 메뉴에서 열린 화면인지(디버그 예외 포함). 아니면 확인 전용.
    bool CanLearnHere() const;

    void SetHoldProgress(float Progress);

    // --- Detail Frame이 있으면 콘텐츠를 프레임 슬롯으로 옮긴다(디자이너 미리보기에도 적용).
    void MoveContentIntoFrame();

    // --- ViewModel 값을 BindWidget들에 반영한다.
    void ApplyViewModel();
    void ApplyHoldProgress();
    void HandleViewModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field);

    // --- Refresh가 ViewModel 여러 필드를 바꾸는 동안에는 구독 반영을 미루고 끝에 한 번 반영한다.
    bool bPushingViewModel = false;
    TSharedPtr<FStreamableHandle> SkillKeyHintClassLoadHandle;

    UPROPERTY(Transient)
    TObjectPtr<UTerSkillNodeWidget> SkillNode;

    float HoldElapsed = 0.0f;
    bool bHolding = false;
    bool bLearnHintCompleted = false;
    bool bLearnHintBlinking = false;
    float LearnHintBlinkElapsed = 0.0f;
    float LearnHintOriginalOpacity = 1.0f;
    bool bReturningHold = false;
    float HoldReturnElapsed = 0.0f;
    float HoldReturnStart = 0.0f;
    UPROPERTY(Transient)
    TObjectPtr<UCurveFloat> ActiveHoldReturnCurve;
    TSharedPtr<FStreamableHandle> HoldReturnCurveLoadHandle;
    TSharedPtr<FStreamableHandle> IconLoadHandle;
};
