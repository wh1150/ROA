#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "InputCoreTypes.h"
#include "TerControllerDiagramWidget.generated.h"

/** Button arrangement and glyphs drawn by the diagram. */
UENUM(BlueprintType)
enum class ETerControllerLayout : uint8
{
	Xbox,
	PlayStation,
	Nintendo
};

/** One action label drawn at the button it is bound to. */
USTRUCT(BlueprintType)
struct FTerControllerBindingEntry
{
	GENERATED_BODY()

	/** Button the action is bound to. */
	UPROPERTY(BlueprintReadOnly, Category="Binding")
	FKey Key;

	UPROPERTY(BlueprintReadOnly, Category="Binding")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category="Binding")
	FName MappingName;

	UPROPERTY(BlueprintReadOnly, Category="Binding")
	int32 MappingSlot = 0;

	/** Required axis controls (move/camera) are shown but cannot be rebound. */
	UPROPERTY(BlueprintReadOnly, Category="Binding")
	bool bLocked = false;
};

/**
 * Outline drawing of a gamepad seen slightly from above, so the shoulder buttons and triggers show on top of the grips.
 * Every bound action gets a label in the left or right column with a leader line to its button.
 * Labels are selectable with Up/Down (Left/Right jumps to the other column) or the mouse,
 * and Accept/click activates the selected label so the owner can rebind it.
 * Everything is painted natively, so the Widget Blueprint needs no designer children.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerControllerDiagramWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerControllerDiagramWidget(const FObjectInitializer& ObjectInitializer);

	/** Replaces the drawn labels. Entries whose key is not on the drawing are skipped. */
	void SetBindings(const TArray<FTerControllerBindingEntry>& InBindings);
	const TArray<FTerControllerBindingEntry>& GetBindings() const { return Bindings; }

	void SetControllerLayout(ETerControllerLayout InLayout);

	int32 GetSelectedIndex() const { return SelectedIndex; }
	const FTerControllerBindingEntry* GetSelectedBinding() const;
	void SelectBinding(int32 BindingIndex);
	/** Top label of the left column / bottom label of the right column. */
	void SelectFirst();
	void SelectLast();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnBindingEvent, int32 /*BindingIndex*/);
	FOnBindingEvent OnBindingSelected;
	FOnBindingEvent OnBindingActivated;

	/** Controller drawing width as a fraction of the widget width; the rest holds the label columns. */
	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram", meta=(ClampMin="0.2", ClampMax="0.8"))
	float ControllerWidthFraction = 0.56f;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FSlateFontInfo LabelFont;

	/** Letters and shoulder names drawn on the buttons. */
	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FSlateFontInfo GlyphFont;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor OutlineColor = FLinearColor(1.f, 1.f, 1.f, 0.85f);

	/** Opaque base under every button so outlines behind it (the top edge under the shoulders) are hidden. */
	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor BodyFillColor = FLinearColor(0.012f, 0.014f, 0.018f, 1.f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor BoundButtonColor = FLinearColor(1.f, 1.f, 1.f, 0.12f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor LineColor = FLinearColor(0.75f, 0.78f, 0.82f, 0.7f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor LabelColor = FLinearColor(1.f, 1.f, 1.f, 1.f);

	/** Selected button, leader line and label plate while the diagram has focus. */
	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor SelectedColor = FLinearColor(0.04f, 0.23f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor LockedLabelColor = FLinearColor(0.45f, 0.47f, 0.5f, 1.f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	float LabelSpacing = 32.f;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FVector2D DesiredSize = FVector2D(880.f, 440.f);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;

public:
	/** One drawn button, in normalized coordinates of the front face or the top edge view. */
	struct FButtonShape
	{
		FKey Key;
		FVector2f Center;
		/** Width and height as fractions of the controller width. */
		FVector2f Size;
		bool bRound = true;
		/** Clockwise tilt in degrees (shoulder buttons follow the slope of the grips). */
		float Angle = 0.f;
		FString Glyph;
	};

private:
	const FButtonShape* FindShape(const FKey& Key) const;
	/** Height used to order labels: 0 at the top of the drawing, growing downwards. */
	float GetOrderY(const FButtonShape& Shape) const;
	bool IsLeftColumn(const FButtonShape& Shape) const;
	int32 FindLabelAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const;
	void RebuildShapes();

	ETerControllerLayout Layout = ETerControllerLayout::Xbox;
	TArray<FButtonShape> Shapes;
	TArray<FTerControllerBindingEntry> Bindings;
	/** Binding indices in navigation order: left column top to bottom, then right column top to bottom. */
	TArray<int32> NavigationOrder;
	/** Painted label plates in local space, indexed like Bindings; used for mouse hit tests. */
	mutable TArray<FSlateRect> LabelRects;
	int32 SelectedIndex = INDEX_NONE;
	bool bFocused = false;
};
