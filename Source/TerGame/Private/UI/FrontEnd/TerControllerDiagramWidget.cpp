#include "UI/FrontEnd/TerControllerDiagramWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerControllerDiagramWidget)

UTerControllerDiagramWidget::UTerControllerDiagramWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	LabelFont = FCoreStyle::GetDefaultFontStyle("Regular", 16);
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);

	// Approximate button positions on Foundation's controller_xboxseries image; tune in the Widget Blueprint.
	const auto Add = [this](const FKey& Key, float X, float Y, bool bLeft) { Callouts.Add({Key, FVector2D(X, Y), bLeft}); };
	Add(EKeys::Gamepad_LeftTrigger, 0.22f, 0.06f, true);
	Add(EKeys::Gamepad_LeftShoulder, 0.25f, 0.15f, true);
	Add(EKeys::Gamepad_LeftThumbstick, 0.27f, 0.38f, true);
	Add(EKeys::Gamepad_DPad_Up, 0.37f, 0.54f, true);
	Add(EKeys::Gamepad_DPad_Left, 0.33f, 0.60f, true);
	Add(EKeys::Gamepad_DPad_Down, 0.37f, 0.66f, true);
	Add(EKeys::Gamepad_DPad_Right, 0.41f, 0.60f, true);
	Add(EKeys::Gamepad_Special_Left, 0.43f, 0.38f, true);
	Add(EKeys::Gamepad_RightTrigger, 0.78f, 0.06f, false);
	Add(EKeys::Gamepad_RightShoulder, 0.75f, 0.15f, false);
	Add(EKeys::Gamepad_Special_Right, 0.57f, 0.38f, false);
	Add(EKeys::Gamepad_FaceButton_Top, 0.73f, 0.28f, false);
	Add(EKeys::Gamepad_FaceButton_Left, 0.68f, 0.36f, false);
	Add(EKeys::Gamepad_FaceButton_Right, 0.78f, 0.36f, false);
	Add(EKeys::Gamepad_FaceButton_Bottom, 0.73f, 0.44f, false);
	Add(EKeys::Gamepad_RightThumbstick, 0.63f, 0.60f, false);
}

TSharedRef<SWidget> UTerControllerDiagramWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DiagramBounds"));
		Bounds->SetMinDesiredWidth(DesiredSize.X);
		Bounds->SetMinDesiredHeight(DesiredSize.Y);
		WidgetTree->RootWidget = Bounds;
	}
	return Super::RebuildWidget();
}

void UTerControllerDiagramWidget::SetKeyLabels(const TMap<FKey, FText>& InLabels)
{
	KeyLabels = InLabels;
	Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerControllerDiagramWidget::SetControllerTexture(UTexture2D* Texture)
{
	if (Texture && ControllerBrush.GetResourceObject() != Texture)
	{
		ControllerBrush.SetResourceObject(Texture);
		ControllerBrush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		ControllerBrush.DrawAs = ESlateBrushDrawType::Image;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

int32 UTerControllerDiagramWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	if (Size.X <= 0.f || Size.Y <= 0.f) { return LayerId; }

	// Controller image, centered.
	const FVector2f ImageAspect = ControllerBrush.ImageSize.X > 0.f && ControllerBrush.ImageSize.Y > 0.f
		? FVector2f(ControllerBrush.ImageSize) : FVector2f(2.f, 1.f);
	float ImageWidth = Size.X * ControllerWidthFraction;
	float ImageHeight = ImageWidth * ImageAspect.Y / ImageAspect.X;
	if (ImageHeight > Size.Y * 0.9f)
	{
		ImageHeight = Size.Y * 0.9f;
		ImageWidth = ImageHeight * ImageAspect.X / ImageAspect.Y;
	}
	const FVector2f ImageOrigin((Size.X - ImageWidth) * 0.5f, (Size.Y - ImageHeight) * 0.5f);
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	if (ControllerBrush.GetResourceObject())
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(ImageWidth, ImageHeight), FSlateLayoutTransform(ImageOrigin)),
			&ControllerBrush, ESlateDrawEffect::None, ControllerBrush.TintColor.GetSpecifiedColor() * Tint);
	}

	// Collect bound callouts per side, ordered top to bottom.
	struct FPlacedLabel { FVector2f Anchor; FString Text; float LabelY; };
	TArray<FPlacedLabel> Left;
	TArray<FPlacedLabel> Right;
	for (const FTerControllerCallout& Callout : Callouts)
	{
		const FText* Label = KeyLabels.Find(Callout.Key);
		if (!Label || Label->IsEmpty()) { continue; }
		const FVector2f Anchor = ImageOrigin + FVector2f(Callout.Anchor.X * ImageWidth, Callout.Anchor.Y * ImageHeight);
		(Callout.bLeftSide ? Left : Right).Add({Anchor, Label->ToString(), Anchor.Y});
	}

	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const float LineHeight = FMath::Max(LabelSpacing, static_cast<float>(FontMeasure->GetMaxCharacterHeight(LabelFont)));
	const auto Layout = [&](TArray<FPlacedLabel>& Labels, bool bLeft)
	{
		Labels.Sort([](const FPlacedLabel& A, const FPlacedLabel& B) { return A.Anchor.Y < B.Anchor.Y; });
		// Push labels apart so rows never overlap, then pull the column back inside the widget.
		for (int32 Index = 1; Index < Labels.Num(); ++Index)
		{
			Labels[Index].LabelY = FMath::Max(Labels[Index].LabelY, Labels[Index - 1].LabelY + LineHeight);
		}
		if (!Labels.IsEmpty())
		{
			const float Overflow = Labels.Last().LabelY + LineHeight * 0.5f - Size.Y;
			if (Overflow > 0.f) { for (FPlacedLabel& Label : Labels) { Label.LabelY -= Overflow; } }
			const float Underflow = LineHeight * 0.5f - Labels[0].LabelY;
			if (Underflow > 0.f) { for (FPlacedLabel& Label : Labels) { Label.LabelY += Underflow; } }
		}

		const float ElbowX = bLeft ? ImageOrigin.X - 16.f : ImageOrigin.X + ImageWidth + 16.f;
		const float LabelEdgeX = bLeft ? ElbowX - 24.f : ElbowX + 24.f;
		for (const FPlacedLabel& Label : Labels)
		{
			const TArray<FVector2f> Points{Label.Anchor, FVector2f(ElbowX, Label.LabelY), FVector2f(LabelEdgeX, Label.LabelY)};
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Points,
				ESlateDrawEffect::None, LineColor * Tint, true, 1.5f);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2f(6.f, 6.f), FSlateLayoutTransform(Label.Anchor - FVector2f(3.f, 3.f))),
				FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, LineColor * Tint);

			const FVector2f TextSize = FVector2f(FontMeasure->Measure(Label.Text, LabelFont));
			const float TextX = bLeft ? LabelEdgeX - 8.f - TextSize.X : LabelEdgeX + 8.f;
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2f(TextX, Label.LabelY - TextSize.Y * 0.5f))),
				Label.Text, LabelFont, ESlateDrawEffect::None, LabelColor * Tint);
		}
	};
	Layout(Left, true);
	Layout(Right, false);
	return LayerId + 3;
}
