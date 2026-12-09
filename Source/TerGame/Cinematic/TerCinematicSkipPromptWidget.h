#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIUserWidget.h"
#include "TerCinematicSkipPromptWidget.generated.h"

class UImage;
class UTerKeyHintWidget;
class UWidgetAnimation;
struct FTerCinematicSkipState;

/**
 * 시네마틱 길게 눌러 건너뛰기 안내. 시네마틱 Extension(Ter.UI.Extension.Cinematic)에 상주하므로 HUD 숨김 중에도 보인다.
 * 플레이어 컨트롤러가 보내는 Ter.Player.Message.CinematicSkip.Changed를 받아,
 * 시네마틱 중 아무 키를 누르면(bShowPrompt) 스킵 키를 띄우고 길게 누르는 동안 키 주변 게이지를 채운다.
 * 배치·문구·스타일은 WBP에서 구성한다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCinematicSkipPromptWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	/** 스킵 안내가 표시 중이면 true. */
	UFUNCTION(BlueprintPure, Category="Ter|Cinematic Skip")
	bool IsPromptShown() const;

	/** 표시 중인 길게 누르기 진행도(0~1). 숨김 중에는 0이다. */
	UFUNCTION(BlueprintPure, Category="Ter|Cinematic Skip")
	float GetHoldProgress() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 표시 여부가 바뀌었다. 추가 연출은 BP에서 처리한다. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Cinematic Skip")
	void OnPromptShownChanged(bool bShown);

	/** 길게 누르기 진행도(0~1)가 바뀌었다. 추가 연출은 BP에서 처리한다. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Cinematic Skip")
	void OnHoldProgressChanged(float Progress);

	/** 게이지 머티리얼에서 진행도를 받는 스칼라 파라미터. 기본값은 M_UI_HUDPrimitives 링의 호 각도다. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Cinematic Skip")
	FName GaugeParameterName = TEXT("ArcSpan");

	/** 진행도 1일 때의 파라미터 값. 호 각도(도)를 쓰는 링이면 360이다. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Cinematic Skip")
	float GaugeParameterScale = 360.0f;

	/** 스킵 키 아이콘. WBP 인스턴스의 Input Action에 IA_CinematicSkip을 지정한다. */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> KeyHint;

	/** 키 주변에서 차오르는 게이지. 머티리얼의 GaugeParameterName에 진행도를 넣는다. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> HoldGauge;

	/** 표시될 때 정방향으로 재생한다. 없으면 바로 보인다. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> ShowAnimation;

private:
	void HandleSkipState(FGameplayTag Channel, const FTerCinematicSkipState& State);
	void SetPromptShown(bool bShown);
	void SetHoldProgress(float Progress);
	void ApplyGauge();

	FGameplayMessageListenerHandle SkipStateListener;
	bool bPromptShown = false;
	float HoldProgress = 0.0f;
};
