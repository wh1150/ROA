#pragma once

#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerGrabMashWidget.generated.h"

class UCurveFloat;
class UImage;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UProgressBar;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UWidgetAnimation;
class UTerGrabMashViewModel;
class UTerKeyHintWidget;
struct FTerGrabMashGaugeMessage;
struct FStreamableHandle;

/** Stalker grab escape gauge: "mash E" prompt + fill bar. Builds a default layout when used directly; a widget
 *  blueprint subclass can provide its own GaugeBar / PromptText / Root instead. */
UCLASS()
class TERGAME_API UTerGrabMashWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// --- 게이지 표시와 입력 반응 -----------------------------
	void SetGauge(float InGauge, float TimeLeft);
	/** A press: the prompt bumps. */
	void Pulse();

protected:
	// --- 위젯 수명 주기 -----------------------------
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// --- 본 또는 소켓에 고정할 게이지 -----------------------------
	/** 보스 메시의 본/소켓에 대응할 GrabBossGaugeAnchor의 좌상단 위치. 이름을 비우면 디자이너 배치를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Anchors")
	FName BossGaugeBoneOrSocket;

	/** 잡힌 플레이어 메시의 본/소켓에 대응할 GrabPlayerGaugeAnchor의 좌상단 위치. 이름을 비우면 디자이너 배치를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Anchors")
	FName PlayerGaugeBoneOrSocket;

	// --- 등장·퇴장 연출 설정 -----------------------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float AppearBlinkDuration = 0.24f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="1", ClampMax="10"))
	int32 AppearBlinkCount = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float BossAppearDelay = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float PlayerAppearDelay = 0.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float KeyHintAppearDelay = 0.20f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float AnchorFadeInDuration = 0.12f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float LineDrawDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float CellRevealDuration = 0.36f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float TextDecodeDuration = 0.28f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance")
	FString TextDecodeCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789#%?");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance", meta=(ClampMin="0.0", Units="s"))
	float FadeOutDuration = 0.18f;

	/** 일시정지와 월드 시간 배율을 HUD 연출에 적용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance")
	bool bUseWorldTimeForAnimation = true;

	/** X는 정규화된 시간, Y는 원형 앵커의 불투명도다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance|Curves")
	TSoftObjectPtr<UCurveFloat> AnchorFadeInCurve;

	/** X는 정규화된 시간, Y는 선이 그려진 비율이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance|Curves")
	TSoftObjectPtr<UCurveFloat> LineDrawCurve;

	/** X는 정규화된 시간, Y는 남은 불투명도다. 기본은 1에서 0으로 감소한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grab Mash|Appearance|Curves")
	TSoftObjectPtr<UCurveFloat> FadeOutCurve;

	// --- 디자이너 위젯 연결 -----------------------------
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> Root;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> GaugeBar;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> WBP_KeyHint;

	// --- 탈출 입력이 게이지에 반영될 때 재생하는 WBP 애니메이션 -----------------------------
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> WA_Clicked;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> GrabBossGauge;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> GrabPlayerGauge;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> GrabBossGaugeAnchor;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> GrabPlayerGaugeAnchor;

	// --- 게이지 데이터 -----------------------------
	UPROPERTY(BlueprintReadOnly, Transient, Category="Grab Mash")
	TObjectPtr<UTerGrabMashViewModel> GrabMashViewModel;

private:
	struct FGaugePresentation
	{
		void Initialize(UImage* Image, USizeBox* Anchor);
		void SetPercent(float Percent);
		void SetSecondaryPercent(float Percent);
		void SetReveal(const FVector& Reveal);

		void PrepareLabel(const FString& Characters);
		void UpdateLabel(float Progress);
		void ResetLabel();

		void UpdateAnchor(USizeBox* Anchor, APlayerController& Player, const FGeometry& ScreenGeometry, FName BoneOrSocket) const;
		void ResetAnchor(USizeBox* Anchor);

		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		FVector2D DesignerTranslation = FVector2D::ZeroVector;
		ESlateVisibility DesignerVisibility = ESlateVisibility::HitTestInvisible;
		float LastPercent = -1.0f;
		float LastSecondaryPercent = -1.0f;
		FVector LastReveal = FVector(-1.0);
		TWeakObjectPtr<UTextBlock> Label;
		FText OriginalLabel;
		FTerUITextDecodeCache LabelDecode;
		bool bLabelDecoded = false;
	};

	// --- 잡기 세션 메시지 -----------------------------
	void HandleGaugeMessage(FGameplayTag Channel, const FTerGrabMashGaugeMessage& Message);
	void ResetGauge();
	void ApplyGaugeMaterials();

	// --- 등장·퇴장 연출 -----------------------------
	void RequestAppearanceCurves();
	void BeginFadeOut();
	void UpdateAppearance(float DeltaSeconds);
	void UpdateGaugeAppearance(FGaugePresentation& Presentation, UWidget* GaugeWidget, float Age);
	float GetAppearBlinkOpacity(float Age) const;

	// --- 세션 및 게이지 상태 -----------------------------
	FGameplayMessageListenerHandle GaugeListener;
	FGuid ActiveSessionId;
	FGaugePresentation BossPresentation;
	FGaugePresentation PlayerPresentation;

	// --- 연출 리소스 및 재생 상태 -----------------------------
	TSharedPtr<FStreamableHandle> AppearanceCurveLoadHandle;
	TWeakObjectPtr<UCurveFloat> ActiveAnchorFadeInCurve;
	TWeakObjectPtr<UCurveFloat> ActiveLineDrawCurve;
	TWeakObjectPtr<UCurveFloat> ActiveFadeOutCurve;
	float AppearElapsed = 0.0f;
	float FadeOutElapsed = 0.0f;
	bool bFadingOut = false;
	float PulseAlpha = 0.0f;
};
