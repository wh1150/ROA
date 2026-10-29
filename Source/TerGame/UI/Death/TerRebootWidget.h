#pragma once

#include "UI/TerUIUserWidget.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "TerRebootWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;
class UVerticalBox;
class UImage;
class UMaterialInstanceDynamic;
class UTerDeathScreenWidget;

// --- TV-off and reboot presentation injected through the FrontEnd extension host.
UCLASS(Abstract, Blueprintable, meta=(DisableNativeTick))
class TERGAME_API UTerRebootWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerRebootWidget(const FObjectInitializer& ObjectInitializer);
	/** Driven by the existing screen fade: 0=covered, 1=world revealed. */
	void SetRebootProgress(float Progress);
	bool BeginTransition(bool bToBlack, const UTerDeathScreenWidget* Style);
	void SetTransitionProgress(float CoveredAlpha);
	void EndTransition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot")
	TSubclassOf<UCommonTextStyle> LogTextStyle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot")
	FLinearColor LogColor = FLinearColor(0.55f, 0.9f, 0.95f, 0.58f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot", meta=(MultiLine="true"))
	TArray<FText> LeftLines;
	/** Array order is the reveal order, starting from the bottom. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot", meta=(MultiLine="true"))
	TArray<FText> RightLines;

	// --- 공용 복호화/생성·완료 블링크. 마지막 줄까지 종료 페이드 전에 복호화를 시작한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot|Text Reveal")
	FTerUITextRevealSettings TextReveal;
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativePreConstruct() override;
	// --- Designer-owned full-screen Image, beneath the existing reboot logs.
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UImage> TransitionImage;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UVerticalBox> LeftRebootLog;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UVerticalBox> RightRebootLog;

private:
	void StartTextReveal(float Duration);
	// --- 복호화는 각 Text, 종료 페이드는 BP의 로그 부모에 적용해 오파시티 충돌을 막는다.
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidget> LeftTerminalFX;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidget> RightTerminalFX;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TransitionMID;
	bool bCovering = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> LeftRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> RightRows;
};
