#pragma once

#include "Blueprint/UserWidget.h"
#include "TerSugetPingWidget.generated.h"

/** Local reticle and projected world ping; never consumes gameplay input. */
UCLASS()
class TERGAME_API UTerSugetPingWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;
};
