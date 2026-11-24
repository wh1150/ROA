#pragma once

#include "Blueprint/UserWidget.h"
#include "TerGrabMashWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UVerticalBox;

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
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> Root;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> GaugeBar;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

private:
	float PulseAlpha = 0.0f;
};
