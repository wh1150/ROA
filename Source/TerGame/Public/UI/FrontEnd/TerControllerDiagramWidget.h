#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "InputCoreTypes.h"
#include "Styling/SlateBrush.h"
#include "TerControllerDiagramWidget.generated.h"

class UTexture2D;

/** One gamepad button anchor on the controller image. */
USTRUCT(BlueprintType)
struct FTerControllerCallout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Callout")
	FKey Key;

	/** Button position on the controller image, normalized 0..1 from the top-left corner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Callout")
	FVector2D Anchor = FVector2D(0.5f, 0.5f);

	/** Label column the leader line runs to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Callout")
	bool bLeftSide = true;
};

/**
 * Controller picture with leader lines from each bound button to a label column.
 * Everything is painted natively, so the Widget Blueprint needs no designer children.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerControllerDiagramWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerControllerDiagramWidget(const FObjectInitializer& ObjectInitializer);

	/** Replaces the label shown for each key. Keys without a label are not drawn. */
	void SetKeyLabels(const TMap<FKey, FText>& InLabels);

	/** Uses the PlayStation controller picture instead of the Xbox one. Anchors are shared. */
	void SetControllerTexture(UTexture2D* Texture);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	TArray<FTerControllerCallout> Callouts;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FSlateBrush ControllerBrush;

	/** Controller image size as a fraction of the widget width (height follows the texture aspect). */
	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram", meta=(ClampMin="0.1", ClampMax="1.0"))
	float ControllerWidthFraction = 0.5f;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FSlateFontInfo LabelFont;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor LineColor = FLinearColor(0.77f, 0.95f, 0.06f, 0.9f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FLinearColor LabelColor = FLinearColor(0.93f, 0.96f, 0.98f, 1.f);

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	float LabelSpacing = 30.f;

	UPROPERTY(EditAnywhere, Category="Ter|ControllerDiagram")
	FVector2D DesiredSize = FVector2D(820.f, 420.f);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TMap<FKey, FText> KeyLabels;
};
