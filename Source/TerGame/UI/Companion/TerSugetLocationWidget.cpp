#include "UI/Companion/TerSugetLocationWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"

void UTerSugetLocationWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree->RootWidget) WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>();
	SetVisibility(bMarkerVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerSugetLocationWidget::SetMarkerData(FVector2D InDirection, float InDistanceMeters, bool bVisible)
{
	Direction = InDirection.IsNearlyZero() ? FVector2D(0.0, 1.0) : InDirection.GetSafeNormal();
	DistanceMeters = FMath::Max(0.0f, InDistanceMeters);
	bMarkerVisible = bVisible;
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	InvalidateLayoutAndVolatility();
}

int32 UTerSugetLocationWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	if (!bMarkerVisible) return Layer;
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Center = Size * 0.5;
	const FVector2D Half = Center - FVector2D(48.0, 48.0);
	if (Half.X <= 0.0 || Half.Y <= 0.0) return Layer;
	const double EdgeScale = 1.0 / FMath::Max(FMath::Abs(Direction.X) / Half.X, FMath::Abs(Direction.Y) / Half.Y);
	const FVector2D Position = Center + Direction * EdgeScale;
	UFont* FontObject = MarkerFont.Get();
	if (!FontObject && GEngine) FontObject = GEngine->GetSmallFont();
	const FSlateFontInfo Font(FontObject, 18, MarkerFont ? FName(TEXT("SystemLog")) : NAME_None);
	const FLinearColor Color = MarkerColor * Style.GetColorAndOpacityTint();
	const FVector2D Side(-Direction.Y, Direction.X);
	const TArray<FVector2D> Points = {Position - Direction * 7.0 + Side * 5.0, Position + Direction * 5.0,
		Position - Direction * 7.0 - Side * 5.0};
	FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 2.0f);
	const int32 Meters = FMath::RoundToInt(DistanceMeters);
	const FString Label = FString::Printf(TEXT("%d m"), Meters);
	const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Font);
	const FVector2D ContentSize(FMath::Max(36.0, TextSize.X),
		TextSize.Y + 36.0);
	// Keep the upright face and distance together, inward from the direction arrow.
	const double TextInset = 14.0 + (FMath::Abs(Direction.X) * ContentSize.X + FMath::Abs(Direction.Y) * ContentSize.Y) * 0.5;
	FVector2D TextPosition =
		Position - Direction * TextInset - ContentSize * 0.5;
	TextPosition.X = FMath::Clamp(TextPosition.X, 8.0, FMath::Max(8.0, Size.X - ContentSize.X - 8.0));
	TextPosition.Y = FMath::Clamp(TextPosition.Y, 8.0, FMath::Max(8.0, Size.Y - ContentSize.Y - 8.0));
	{
		const FVector2D FaceOrigin = TextPosition + FVector2D((ContentSize.X - 36.0) * 0.5, 0.0);
		const auto DrawFaceLine = [&](const TArray<FVector2D>& LocalPoints, float Thickness)
		{
			FSlateDrawElement::MakeLines(DrawElements, Layer + 1,
				Geometry.ToPaintGeometry(FVector2D(36.0, 32.0), FSlateLayoutTransform(FaceOrigin)),
				LocalPoints, ESlateDrawEffect::None, Color, true, Thickness);
		};
		// A round shell, curved visor seams and two happy eyes, drawn without a texture asset.
		TArray<FVector2D> Shell;
		for (int32 Index = 0; Index <= 32; ++Index)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Index / 32.0;
			Shell.Add(FVector2D(18.0 + 16.0 * FMath::Cos(Angle), 16.0 + 14.0 * FMath::Sin(Angle)));
		}
		DrawFaceLine(Shell, 2.0f);
		DrawFaceLine({FVector2D(4, 10), FVector2D(10, 12), FVector2D(18, 13), FVector2D(26, 12), FVector2D(32, 10)}, 1.5f);
		DrawFaceLine({FVector2D(4, 23), FVector2D(10, 21), FVector2D(18, 20), FVector2D(26, 21), FVector2D(32, 23)}, 1.5f);
		for (double EyeX : {11.0, 25.0})
		{
			DrawFaceLine({FVector2D(EyeX - 2.5, 18), FVector2D(EyeX - 1.5, 15.5),
				FVector2D(EyeX + 1.5, 15.5), FVector2D(EyeX + 2.5, 18)}, 2.5f);
		}
		TextPosition += FVector2D((ContentSize.X - TextSize.X) * 0.5, 36.0);
	}
	FSlateDrawElement::MakeText(DrawElements, Layer + 1,
		Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TextPosition)), Label, Font,
		ESlateDrawEffect::None, FLinearColor(1, 1, 1, Color.A));
	return Layer + 1;
}
