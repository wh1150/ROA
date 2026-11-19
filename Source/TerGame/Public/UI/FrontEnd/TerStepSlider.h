#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/Style/TerUIPalette.h"
#include "TerStepSlider.generated.h"

struct FStreamableHandle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerStepSliderValueChanged, float, Value);

/**
 * Segmented 0..NumSteps slider (UI Material Lab pip style).
 * Mouse hover previews the step under the cursor and a click or drag commits it.
 * Gamepad/keyboard Left and Right move one step; Up and Down keep normal navigation.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerStepSlider : public UCommonUserWidget, public ITerUIInvertible
{
	GENERATED_BODY()

public:
	UTerStepSlider(const FObjectInitializer& ObjectInitializer);

	/** Sets the value, snapped to the nearest step. Does not broadcast OnValueChanged. */
	UFUNCTION(BlueprintCallable, Category="Ter|StepSlider")
	void SetValue(float InValue);

	// --- 읽기 전용 게이지의 표시 비율이다. 음수이면 원래 단계 표시로 복귀한다.
	UFUNCTION(BlueprintCallable, Category="Ter|StepSlider")
	void SetDisplayPercent(float Percent);

	// --- 전력 프리뷰 전용 머티리얼에 실제/예상 채움과 상태 색상을 전달한다.
	void SetGaugePreview(float Percent, FLinearColor FillColor, FLinearColor DeltaColor, bool bOverBudget);

	UFUNCTION(BlueprintPure, Category="Ter|StepSlider")
	float GetValue() const;

	UFUNCTION(BlueprintCallable, Category="Ter|StepSlider")
	void SetStep(int32 InStep, bool bBroadcast = false);

	UFUNCTION(BlueprintPure, Category="Ter|StepSlider")
	int32 GetStep() const { return Step; }

	/** Nearest step for a value in [MinValue, MaxValue]. */
	UFUNCTION(BlueprintPure, Category="Ter|StepSlider")
	int32 ValueToStep(float InValue) const;

	/** Step index (0..NumSteps) under a local X position inside the given width. */
	static int32 StepFromLocalX(float LocalX, float Width, int32 NumSteps);

	UPROPERTY(BlueprintAssignable, Category="Ter|StepSlider")
	FTerStepSliderValueChanged OnValueChanged;

	/** Hover/focus notifications used by setting rows that show contextual panels. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInteractionChanged, UTerStepSlider*, bool);
	FOnInteractionChanged OnInteractionChanged;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|StepSlider")
	float MinValue = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|StepSlider")
	float MaxValue = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|StepSlider", meta=(ClampMin="1", ClampMax="100"))
	int32 NumSteps = 10;

	/** Pip brush. Assign a UI Material Lab segmented/SDF material instance for the final look. */
	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FSlateBrush SegmentBrush;

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FLinearColor FilledColor = FLinearColor(0.04f, 0.23f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FLinearColor PreviewColor = FLinearColor(0.04f, 0.23f, 1.f, 0.45f);

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FLinearColor EmptyColor = FLinearColor(1.f, 1.f, 1.f, 0.12f);

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FLinearColor FocusOutlineColor = FLinearColor(1.f, 1.f, 1.f, 0.85f);

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	float SegmentGap = 4.f;

	// --- 칸 본체가 이 폭보다 좁아지면 설정한 갭을 자동으로 줄인다.
	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style", meta=(ClampMin="0", ToolTip="갭 자동 축소를 시작하는 칸 너비. Slate 논리 픽셀 단위, 기본값 4."))
	float MinSegmentWidth = 4.f;

	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	FVector2D DesiredSize = FVector2D(360.f, 28.f);

	/** M_UI_Tech_Gauge (segmented gauge). When set it replaces the pip drawing; colors come from MPC_UI_Global. */
	UPROPERTY(EditAnywhere, Category="Ter|StepSlider|Style")
	TObjectPtr<UMaterialInterface> GaugeMaterial;

	virtual void SetSkinInversion(float Inversion) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply) override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;

private:
	void CommitStep(int32 NewStep);
	void HandleDefaultGaugeLoaded();
	TSharedPtr<FStreamableHandle> DefaultGaugeLoadHandle;

	int32 Step = 10;
	int32 PreviewStep = INDEX_NONE;
	TOptional<float> DisplayPercent;
	float GaugePreviewPercent = -1.0f;
	FLinearColor GaugeFillColor = FLinearColor::White;
	FLinearColor GaugeDeltaColor = FLinearColor::White;
	bool bGaugeOverBudget = false;
	bool bGaugeColorsInitialized = false;
	float SkinInversion = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GaugeInstance;
	FSlateBrush GaugeBrush;
	bool bDragging = false;
	bool bFocused = false;
};
