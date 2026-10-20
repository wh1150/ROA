#pragma once

#include "Blueprint/UserWidget.h"
#include "TerSugetPingWidget.generated.h"

class UBackgroundBlur;
class UMaterialInterface;
class UTerCameraComponent;
class UTerSugetCommandWheelWidget;

/** Existing gameplay adapter: reticle, blur, world ping and default wheel placement. */
UCLASS()
class TERGAME_API UTerSugetPingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTerSugetPingWidget(const FObjectInitializer& ObjectInitializer);
	UTerSugetCommandWheelWidget* GetCommandWheelWidget() const { return CommandWheel; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerSugetCommandWheelWidget> CommandWheel;

	UPROPERTY(Transient)
	TObjectPtr<UBackgroundBlur> CommandWheelBlur;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMaterialInterface> CommandWheelGradientBlurMaterial;

	TWeakObjectPtr<UTerCameraComponent> GradientBlurCamera;
	TWeakObjectPtr<UMaterialInterface> AppliedGradientBlurMaterial;
	bool bHadDynamicPaint = false;
	void ClearGradientBlur();
};
