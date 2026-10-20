#pragma once

#include "Blueprint/UserWidget.h"
#include "TerSugetLocationWidget.generated.h"

class UFont;

/** Presentation only. The host supplies camera-relative direction, meters and visibility. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerSugetLocationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Direction: +X right, +Y down. The host hides on-screen targets and menus. */
	UFUNCTION(BlueprintCallable, Category="Suget|Location")
	void SetMarkerData(FVector2D InDirection, float InDistanceMeters, bool bVisible);

protected:
	virtual void NativeOnInitialized() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Suget|Location", meta=(AllowPrivateAccess="true"))
	FLinearColor MarkerColor = FLinearColor(0.1f, 0.8f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Suget|Location", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UFont> MarkerFont;

	FVector2D Direction = FVector2D(0.0, 1.0);
	float DistanceMeters = 0.0f;
	bool bMarkerVisible = false;
};
