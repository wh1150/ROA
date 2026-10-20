#pragma once

#include "Blueprint/UserWidget.h"
#include "TerSugetCommandWheelWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSugetWheelSelectionEvent, int32, Index, const FText&, Label);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSugetWheelCancelEvent);

/** Presentation-only radial wheel. Its host supplies input, layout and lifetime. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerSugetCommandWheelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr float WheelScale = 2.0f;
	static constexpr float SelectionDeadZone = 42.0f * WheelScale;

	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void SetLabels(const TArray<FText>& InLabels);

	/** Accumulated drag in DPI-corrected logical units; +X right, +Y down. */
	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void SetDragOffset(FVector2D InOffset);

	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void SetWheelOpen(bool bOpen);

	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void SetWheelRenderScale(float InScale);

	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void SetCaptionBelowCenter(bool bBelow);

	/** Emits committed, or canceled when inside the dead zone. Does not close the wheel. */
	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void ConfirmSelection();

	/** Emits canceled. Does not close the wheel or change the camera. */
	UFUNCTION(BlueprintCallable, Category="Suget|CommandWheel")
	void CancelSelection();

	/** Zero-based clockwise index from twelve o'clock; -1 means no selection. */
	UFUNCTION(BlueprintPure, Category="Suget|CommandWheel")
	int32 GetSelectedIndex() const;

	UPROPERTY(BlueprintAssignable, Category="Suget|CommandWheel")
	FTerSugetWheelSelectionEvent OnSelectionChanged;

	UPROPERTY(BlueprintAssignable, Category="Suget|CommandWheel")
	FTerSugetWheelSelectionEvent OnSelectionCommitted;

	UPROPERTY(BlueprintAssignable, Category="Suget|CommandWheel")
	FTerSugetWheelCancelEvent OnSelectionCanceled;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	void UpdateSelection();
	void InvalidateWheelPaint() const;
	void PaintCommandWheel(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
		int32 Layer, const FLinearColor& Tint, const TArray<FText>& Labels,
		const FVector2D& WheelCenter, float RenderScale, bool bKeepAimVisible) const;

	UPROPERTY(Transient)
	TArray<FText> WheelLabels;

	FVector2D DragOffset = FVector2D::ZeroVector;
	FVector2D CommandWheelTilt = FVector2D::ZeroVector;
	float WheelRenderScale = WheelScale;
	bool bWheelOpen = false;
	bool bCaptionBelowCenter = false;
	int32 LastSelectedIndex = INDEX_NONE;
};
