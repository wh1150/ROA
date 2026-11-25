#pragma once

#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerGrabMashWidget.generated.h"

class UImage;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UProgressBar;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UTerGrabMashViewModel;
class UTerKeyHintWidget;
struct FTerGrabMashGaugeMessage;

/** Stalker grab escape gauge: "mash E" prompt + fill bar. Builds a default layout when used directly; a widget
 *  blueprint subclass can provide its own GaugeBar / PromptText / Root instead. */
UCLASS()
class TERGAME_API UTerGrabMashWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetGauge(float InGauge, float TimeLeft);
	/** A press: the prompt bumps. */
	void Pulse();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> Root;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> GaugeBar;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> WBP_KeyHint;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Grab Mash")
	TObjectPtr<UTerGrabMashViewModel> GrabMashViewModel;

	// --- 본 또는 소켓에 고정할 게이지 -----------------------------
	/** 보스 메시의 본/소켓에 대응할 GrabBossGaugeAnchor의 좌상단 위치. 이름을 비우면 디자이너 배치를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Anchors")
	FName BossGaugeBoneOrSocket;

	/** 잡힌 플레이어 메시의 본/소켓에 대응할 GrabPlayerGaugeAnchor의 좌상단 위치. 이름을 비우면 디자이너 배치를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Anchors")
	FName PlayerGaugeBoneOrSocket;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float AppearBlinkDuration = 0.24f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="1", ClampMax="10"))
	int32 AppearBlinkCount = 3;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> GrabBossGauge;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> GrabPlayerGauge;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> GrabBossGaugeAnchor;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> GrabPlayerGaugeAnchor;

private:
	struct FGaugePresentation
	{
		void Initialize(UImage* Image, USizeBox* Anchor);
		void SetPercent(float Percent);
		void SetSecondaryPercent(float Percent);
		void UpdateAnchor(USizeBox* Anchor, APlayerController& Player, const FGeometry& ScreenGeometry, FName BoneOrSocket) const;
		void ResetAnchor(USizeBox* Anchor);

		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		FVector2D DesignerTranslation = FVector2D::ZeroVector;
		ESlateVisibility DesignerVisibility = ESlateVisibility::HitTestInvisible;
		float LastPercent = -1.0f;
		float LastSecondaryPercent = -1.0f;
	};

	void HandleGaugeMessage(FGameplayTag Channel, const FTerGrabMashGaugeMessage& Message);
	void ResetGauge();
	void ApplyGaugeMaterials();

	FGameplayMessageListenerHandle GaugeListener;
	FGuid ActiveSessionId;
	FGaugePresentation BossPresentation;
	FGaugePresentation PlayerPresentation;
	float AppearBlinkElapsed = 0.0f;
	float PulseAlpha = 0.0f;
};
