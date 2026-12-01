#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "UI/TerUIDialogBase.h"
#include "TerPopupDialogWidget.generated.h"

class UButton;
class UCommonRichTextBlock;
class UCommonTextBlock;
class UImage;
class UMaterialInterface;
class UScrollBox;
class UTerKeyHintWidget;
class UTerPopupDialogWidget;
class UTexture2D;

// --- 팝업 한 페이지. 이미지는 선택이며 텍스처와 머티리얼 중 하나를 쓴다(둘 다 있으면 텍스처).
USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupPage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup", meta=(MultiLine="true"))
	FText Body;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	TSoftObjectPtr<UTexture2D> ImageTexture;

	// --- 플립북·미디어 텍스처 같은 움직이는 그림은 UI 머티리얼로 넣는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	TSoftObjectPtr<UMaterialInterface> ImageMaterial;

	// --- 표시 크기. 0이면 텍스처는 원본 크기, 머티리얼은 512x288을 쓴다. 영역보다 크면 비율을 유지해 줄인다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	FVector2D ImageSize = FVector2D::ZeroVector;
};

// --- PopupId(RowName)별 팝업 문구. 문구 소유는 UI이며 이벤트 쪽은 PopupId만 보낸다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupContentRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	FText Title;

	// --- 방향키 좌우로 넘긴다. 확인·뒤로는 마지막 페이지에서만 팝업을 닫는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Popup")
	TArray<FTerPopupPage> Pages;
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

	// --- PopupId 행을 찾아 첫 페이지를 표시하고 닫힘 알림을 다시 받을 수 있게 한다.
	void ShowPopup(FName PopupId);

	// --- 닫는다. 닫힘 알림은 처음 한 번만 보낸다. 입력 경로의 마지막 페이지 제한은 호출하는 쪽에서 건다.
	UFUNCTION(BlueprintCallable, Category="Ter|Popup")
	void RequestDismiss(ETerUIDialogResult Result);

	// --- 요청 쪽이 취소한 팝업을 닫는다. 닫힘 알림을 보내지 않는다.
	void CloseWithoutDismiss();

	// --- 페이지를 넘긴다. 처음과 끝에서 멈추며 순환하지 않는다.
	UFUNCTION(BlueprintCallable, Category="Ter|Popup")
	void ShowNextPage();

	UFUNCTION(BlueprintCallable, Category="Ter|Popup")
	void ShowPreviousPage();

	UFUNCTION(BlueprintPure, Category="Ter|Popup")
	int32 GetPageIndex() const;

	UFUNCTION(BlueprintPure, Category="Ter|Popup")
	int32 GetPageCount() const;

	UFUNCTION(BlueprintPure, Category="Ter|Popup")
	bool IsLastPage() const;

	// --- 페이지를 표시했다(열 때와 페이지가 바뀔 때마다). 페이지 화살표의 활성·모양은 WBP에서 처리한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Popup")
	void OnPageChanged(int32 InPageIndex, int32 InPageCount);

	virtual void SetupDialog(const FTerUIDialogDescriptor& Descriptor) override;

	// --- 확인·뒤로·외부 제거 중 처음 한 번만 호출된다.
	FTerPopupDismissed OnPopupDismissed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event,
		const FNavigationReply& DefaultReply) override;
	virtual FReply NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	// --- RowName = PopupId, 행 구조체 FTerPopupContentRow.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerPopupContentRow"))
	TObjectPtr<UDataTable> ContentTable;

	// --- 방향키 위아래와 패드 오른쪽 스틱의 스크롤 속도(px).
	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup", meta=(ClampMin="1"))
	float KeyScrollStep = 48.f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup", meta=(ClampMin="1"))
	float AnalogScrollSpeed = 24.f;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> HeaderText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonRichTextBlock> BodyText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UScrollBox> BodyScroll;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> PageImage;

	// --- 선택 사항. 이미지가 없는 페이지에서 이미지 영역 전체를 접는다. 없으면 PageImage만 접는다.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> PageImageBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> PageText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ConfirmButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> ConfirmHint;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> BackHint;

private:
	UFUNCTION()
	void HandleConfirmClicked();

	UFUNCTION()
	void HandleBackHintClicked();

	void ApplyPage();
	void ApplyPageImage(const FTerPopupPage& Page);
	void ScrollBody(float Delta);

	// --- 확인·뒤로 입력 경로. 마지막 페이지가 아니면 아무것도 하지 않는다.
	void TryDismissFromInput(ETerUIDialogResult Result);

	TArray<FTerPopupPage> Pages;
	int32 PageIndex = 0;

	// --- ShowPopup 전과 닫힘 알림 이후에는 true다.
	bool bDismissed = true;
};
