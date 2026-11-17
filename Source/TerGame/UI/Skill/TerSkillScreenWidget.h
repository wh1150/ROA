#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerSkillScreenWidget.generated.h"

class UButton;
class UImage;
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

    // --- 오른쪽 상세 패널 폭(DetailBox).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill UI|Look", meta=(ClampMin="100"))
    float DetailPanelWidth = 400.0f;

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnDeactivated() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual void NativeOnActivated() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> Background;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> DetailBox;

    // --- 마우스용 닫기 버튼. 패드 포커스는 트리에 남도록 포커스를 받지 않는다(패드는 B로 닫는다).
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> CloseButton;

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
    void HandleSkillsChanged();
    FDelegateHandle SkillsChangedHandle;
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
    void HandleLearnRequested(UTerSkillNodeWidget* Node);
};
