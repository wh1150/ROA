#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "UI/TerUIDialogBase.h"
#include "TerPopupDialogWidget.generated.h"

class UButton;
class UCommonTextBlock;
class UTerKeyHintWidget;
class UTerPopupDialogWidget;

// --- PopupId(RowName)별 팝업 문구. 문구 소유는 UI이며 이벤트 쪽은 PopupId만 보낸다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupContentRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup", meta=(MultiLine="true"))
	FText Body;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTerPopupDismissed, UTerPopupDialogWidget*);

/**
 * Modal 레이어의 범용 안내 팝업. 확인·뒤로 입력이나 외부 제거로 한 번만 닫힘을 알린다.
 * UTerUIDialogBase::OnDialogClosed는 스택에서 덮여 비활성화될 때도 Cancelled로 확정되므로 닫힘 판정에 쓰지 않는다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerPopupDialogWidget : public UTerUIDialogBase
{
	GENERATED_BODY()

public:
	UTerPopupDialogWidget(const FObjectInitializer& ObjectInitializer);

	// --- PopupId 행을 찾아 문구를 표시하고 닫힘 알림을 다시 받을 수 있게 한다.
	void ShowPopup(FName PopupId);

	// --- 사용자 입력으로 닫는다. 닫힘 알림은 처음 한 번만 보낸다.
	UFUNCTION(BlueprintCallable, Category="Ter|Popup")
	void RequestDismiss(ETerUIDialogResult Result);

	// --- 요청 쪽이 취소한 팝업을 닫는다. 닫힘 알림을 보내지 않는다.
	void CloseWithoutDismiss();

	virtual void SetupDialog(const FTerUIDialogDescriptor& Descriptor) override;

	// --- 확인·뒤로·외부 제거 중 처음 한 번만 호출된다.
	FTerPopupDismissed OnPopupDismissed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	// --- RowName = PopupId, 행 구조체 FTerPopupContentRow.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerPopupContentRow"))
	TObjectPtr<UDataTable> ContentTable;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> HeaderText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> BodyText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ConfirmButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> ConfirmHint;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> BackHint;

private:
	UFUNCTION()
	void HandleConfirmClicked();

	// --- ShowPopup 전과 닫힘 알림 이후에는 true다.
	bool bDismissed = true;
};
