#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Tutorial/TerUIGuideTypes.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerUIGuideTextWidget.generated.h"

class UCommonRichTextBlock;
class UMaterialInstanceDynamic;
class USizeBox;
class UTerKeyHintWidget;
class UWidget;
struct FTerUIGuideChangedMessage;

UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerUIGuideTextWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerUIGuideTextWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonRichTextBlock> GuideText;

	// --- 선택 사항. 텍스트와 NextHint를 담아 함께 움직이는 캔버스 자식(텍스트 박스). 없으면 GuideText를 옮긴다.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> TextPanel;

	// --- 선택 사항. 텍스트 박스 배경. 딤드가 없는 단계에서만 보인다.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> TextBackground;

	// --- 선택 사항. 단계의 TextBoxSize를 적용한다(축별 0 = 내용에 맞춤).
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> TextBoxSize;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> NextHint;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> InputBlocker;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> DimLayer;

private:
	void HandleGuideChanged(FGameplayTag Channel, const FTerUIGuideChangedMessage& Message);
	void RefreshGuideText();

	UFUNCTION()
	void HandleNextHintClicked();

	// --- 딤드 머티리얼에 하이라이트 영역을 넣는다(단계가 바뀔 때).
	void ApplyHighlights(const FTerUIGuideStep* Step, bool bDimmed);
	// --- 위젯에 붙은 텍스트 박스 위치를 다시 계산한다(틱). 대상이 없으면 화면 위치에 둔다.
	void UpdateAttachedTextPanel(const FGeometry& MyGeometry);
	UWidget* FindAttachTarget() const;
	void PlaceTextPanel(const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Position);
	UWidget* GetTextPanel() const;

	FGameplayMessageListenerHandle GuideListener;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DimMaterial;

	// --- 현재 단계에서 복사한 부착 정보.
	FName AttachTarget;
	ETerUIGuideAttachSide AttachSide = ETerUIGuideAttachSide::Below;
	float AttachPadding = 0.f;
	FVector2D FallbackPosition = FVector2D(0.5, 0.5);
	FVector2D LastLayerSize = FVector2D::ZeroVector;
	bool bAttachActive = false;
	bool bHighlightsActive = false;
	bool bWarnedMissingTarget = false;
};
