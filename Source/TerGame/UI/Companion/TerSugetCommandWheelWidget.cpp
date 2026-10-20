#include "UI/Companion/TerSugetCommandWheelWidget.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SWidget.h"

void UTerSugetCommandWheelWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(bWheelOpen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerSugetCommandWheelWidget::InvalidateWheelPaint() const
{
	if (!bWheelOpen) return;
	if (TSharedPtr<SWidget> Widget = GetCachedWidget()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSugetCommandWheelWidget::SetLabels(const TArray<FText>& InLabels)
{
	const int32 LabelCount = FMath::Max(2, InLabels.Num());
	bool bSameLabels = WheelLabels.Num() == LabelCount;
	for (int32 Index = 0; bSameLabels && Index < LabelCount; ++Index)
	{
		const FText& Label = InLabels.IsValidIndex(Index) ? InLabels[Index] : FText::GetEmpty();
		bSameLabels = WheelLabels[Index].IdenticalTo(Label);
	}
	if (bSameLabels) return;
	WheelLabels = InLabels;
	while (WheelLabels.Num() < 2) WheelLabels.Add(FText::GetEmpty());
	UpdateSelection();
	InvalidateWheelPaint();
}

void UTerSugetCommandWheelWidget::SetDragOffset(FVector2D InOffset)
{
	if (DragOffset == InOffset) return;
	DragOffset = InOffset;
	UpdateSelection();
}

void UTerSugetCommandWheelWidget::SetWheelOpen(bool bOpen)
{
	if (!bOpen)
	{
		DragOffset = FVector2D::ZeroVector;
		CommandWheelTilt = FVector2D::ZeroVector;
	}
	if (bWheelOpen == bOpen) return;
	bWheelOpen = bOpen;
	SetVisibility(bOpen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UpdateSelection();
}

void UTerSugetCommandWheelWidget::SetWheelRenderScale(float InScale)
{
	const float Scale = FMath::Max(0.1f, InScale);
	if (WheelRenderScale == Scale) return;
	WheelRenderScale = Scale;
	InvalidateWheelPaint();
}

void UTerSugetCommandWheelWidget::SetCaptionBelowCenter(bool bBelow)
{
	if (bCaptionBelowCenter == bBelow) return;
	bCaptionBelowCenter = bBelow;
	InvalidateWheelPaint();
}

void UTerSugetCommandWheelWidget::ConfirmSelection()
{
	if (!bWheelOpen) return;
	const int32 Selected = GetSelectedIndex();
	if (WheelLabels.IsValidIndex(Selected)) OnSelectionCommitted.Broadcast(Selected, WheelLabels[Selected]);
	else OnSelectionCanceled.Broadcast();
}

void UTerSugetCommandWheelWidget::CancelSelection()
{
	if (bWheelOpen) OnSelectionCanceled.Broadcast();
}

void UTerSugetCommandWheelWidget::UpdateSelection()
{
	const int32 Selected = GetSelectedIndex();
	if (Selected != LastSelectedIndex)
	{
		LastSelectedIndex = Selected;
		InvalidateWheelPaint();
		OnSelectionChanged.Broadcast(Selected, WheelLabels.IsValidIndex(Selected) ? WheelLabels[Selected] : FText::GetEmpty());
	}
}

void UTerSugetCommandWheelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bWheelOpen) return;
	const double Strength = FMath::Clamp((DragOffset.Size() - SelectionDeadZone) / (90.0 * WheelScale), 0.0, 1.0);
	const FVector2D Tilt = FMath::Vector2DInterpTo(CommandWheelTilt, DragOffset.GetSafeNormal() * Strength, InDeltaTime, 12.0f);
	if (CommandWheelTilt == Tilt) return;
	CommandWheelTilt = Tilt;
	UpdateSelection();
	InvalidateWheelPaint();
}

int32 UTerSugetCommandWheelWidget::GetSelectedIndex() const
{
	if (!bWheelOpen) return INDEX_NONE;
	const int32 SectorCount = FMath::Max(2, WheelLabels.Num());
	const double SectorAngle = 2.0 * PI / SectorCount;
	const double FirstBoundary = -PI * 0.5 - SectorAngle * 0.5;
	const FVector2D TiltDirection = CommandWheelTilt.GetSafeNormal();
	const double TiltAngle = FMath::DegreesToRadians(22.0) * CommandWheelTilt.Size();
	const double TiltCos = FMath::Cos(TiltAngle);
	const double TiltSin = FMath::Sin(TiltAngle);
	const double PerspectiveDistance = 560.0 * WheelScale;
	int32 Selected = INDEX_NONE;
	if (DragOffset.SizeSquared() >= FMath::Square(SelectionDeadZone))
	{
		// The first sector is always centered on twelve o'clock, regardless of count.
		// Undo the perspective before hit testing, so the visible panel edges agree with selection.
		const FVector2D ScreenOffset = DragOffset;
		const double ScreenAlong = FVector2D::DotProduct(ScreenOffset, TiltDirection);
		const double PlaneAlong = ScreenAlong * PerspectiveDistance / (TiltCos * PerspectiveDistance + ScreenAlong * TiltSin);
		const double Perspective = PerspectiveDistance / (PerspectiveDistance - PlaneAlong * TiltSin);
		const FVector2D PlaneOffset = (ScreenOffset - TiltDirection * ScreenAlong) / Perspective + TiltDirection * PlaneAlong;
		const double Angle = FMath::Atan2(PlaneOffset.Y, PlaneOffset.X) - FirstBoundary;
		Selected = (FMath::FloorToInt(Angle / SectorAngle) + SectorCount) % SectorCount;
	}
	return Selected;
}

int32 UTerSugetCommandWheelWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled) + 1;
	if (bWheelOpen) PaintCommandWheel(Geometry, DrawElements, Layer, Style.GetColorAndOpacityTint(),
		WheelLabels, Geometry.GetLocalSize() * 0.5, WheelRenderScale, bCaptionBelowCenter);
	return Layer + 2;
}

void UTerSugetCommandWheelWidget::PaintCommandWheel(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
	int32 Layer, const FLinearColor& Tint, const TArray<FText>& Labels,
	const FVector2D& WheelCenter, float RenderScale, bool bKeepAimVisible) const
{
	const FVector2D Center = WheelCenter;
	const int32 SectorCount = FMath::Max(2, Labels.Num());
	const double SectorAngle = 2.0 * PI / SectorCount;
	const double FirstBoundary = -PI * 0.5 - SectorAngle * 0.5;
	const float HalfGap = static_cast<float>(FMath::Min(0.018, SectorAngle * 0.04));
	constexpr float InnerRadius = 78.0f;
	constexpr float OuterRadius = 172.0f;
	constexpr int32 Steps = 64;
	const FSlateResourceHandle Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(
		*FCoreStyle::Get().GetBrush("WhiteBrush"));
	const FVector2D TiltDirection = CommandWheelTilt.GetSafeNormal();
	const double TiltAngle = FMath::DegreesToRadians(22.0) * CommandWheelTilt.Size();
	const double TiltCos = FMath::Cos(TiltAngle);
	const double TiltSin = FMath::Sin(TiltAngle);
	const double PerspectiveDistance = 560.0 * RenderScale;
	const auto Project = [&](const FVector2D& PlanePosition)
	{
		const FVector2D Position = PlanePosition * RenderScale;
		const double AlongTilt = FVector2D::DotProduct(Position, TiltDirection);
		const FVector2D Foreshortened = Position + TiltDirection * (AlongTilt * (TiltCos - 1.0));
		// Positive depth brings the selected side of the annulus toward the viewer.
		const double Perspective = PerspectiveDistance / (PerspectiveDistance - AlongTilt * TiltSin);
		return Center + Foreshortened * Perspective;
	};
	const auto Point = [&](float Angle, float Radius)
	{
		return Project(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
	};
	const auto DrawBand = [&](float Start, float End, float Inner, float Outer,
		const FLinearColor& InnerColor, const FLinearColor& OuterColor)
	{
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve((Steps + 1) * 2);
		Indices.Reserve(Steps * 6);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = FMath::Lerp(Start, End, static_cast<float>(Step) / Steps);
			for (int32 Edge = 0; Edge < 2; ++Edge)
			{
				const FVector2D Position = Point(Angle, Edge ? Outer : Inner);
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
					Geometry.GetAccumulatedRenderTransform(), FVector2f(Position),
					FVector2f(0.5f, 0.5f), ((Edge ? OuterColor : InnerColor) * Tint).ToFColor(true)));
			}
			if (Step < Steps)
			{
				const SlateIndex Index = static_cast<SlateIndex>(Step * 2);
				Indices.Append({Index, static_cast<SlateIndex>(Index + 1), static_cast<SlateIndex>(Index + 2),
					static_cast<SlateIndex>(Index + 1), static_cast<SlateIndex>(Index + 3), static_cast<SlateIndex>(Index + 2)});
			}
		}
		FSlateDrawElement::MakeCustomVerts(DrawElements, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
	};
	const auto DrawLine = [&](const TArray<FVector2D>& Points, float Alpha, float Width)
	{
		if (Width <= 1.0f)
		{
			FSlateDrawElement::MakeLines(DrawElements, Layer + 1, Geometry.ToPaintGeometry(), Points,
				ESlateDrawEffect::None, FLinearColor(0.01f, 0.015f, 0.01f, Alpha * 0.28f) * Tint,
				true, (Width + 0.8f) * RenderScale);
		}
		FSlateDrawElement::MakeLines(DrawElements, Layer + 1, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, FLinearColor(0.94f, 0.96f, 0.9f, Alpha) * Tint, true, Width * RenderScale);
	};
	const auto DrawArc = [&](float Start, float End, float Radius, float Alpha, float Width)
	{
		TArray<FVector2D> Points;
		Points.Reserve(Steps + 1);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			Points.Add(Point(FMath::Lerp(Start, End, static_cast<float>(Step) / Steps), Radius));
		}
		DrawLine(Points, Alpha, Width);
	};
	// Paired hairlines taper out rather than closing into a heavy outside circle.
	const auto DrawSpoke = [&](float Angle, bool bSelected)
	{
		constexpr int32 Segments = 12;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const float T0 = static_cast<float>(Segment) / Segments;
			const float T1 = static_cast<float>(Segment + 1) / Segments;
			const float Radius0 = FMath::Lerp(InnerRadius + 1.0f, OuterRadius + 25.0f, T0);
			const float Radius1 = FMath::Lerp(InnerRadius + 1.0f, OuterRadius + 25.0f, T1);
			const float Fade = 1.0f - T1 * T1 * (3.0f - 2.0f * T1);
			const TArray<FVector2D> Points = {Point(Angle, Radius0), Point(Angle, Radius1)};
			if (bSelected) DrawLine(Points, Fade * 0.075f, 5.0f);
			DrawLine(Points, Fade * (bSelected ? 0.95f : 0.68f), 0.85f);
		}
	};
	const auto DrawLabel = [&](const FText& Text, const FVector2D& PlanePosition, int32 FontSize,
		const FLinearColor& Color, bool bOnWheel)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FontSize * RenderScale);
		const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		const FVector2D Position = bOnWheel ? Project(PlanePosition) :
			Center + (bKeepAimVisible ? FVector2D(0, 52.0f * RenderScale) : FVector2D::ZeroVector);
		// The local projection basis tilts and scales each label with its panel.
		const FVector2D AxisX = bOnWheel ? Project(PlanePosition + FVector2D(1.0 / RenderScale, 0)) - Position : FVector2D(1, 0);
		const FVector2D AxisY = bOnWheel ? Project(PlanePosition + FVector2D(0, 1.0 / RenderScale)) - Position : FVector2D(0, 1);
		const FMatrix2x2 Basis(static_cast<float>(AxisX.X), static_cast<float>(AxisX.Y),
			static_cast<float>(AxisY.X), static_cast<float>(AxisY.Y));
		const FVector2D TextOrigin = Position - (AxisX * Size.X + AxisY * Size.Y) * 0.5;
		const FPaintGeometry ShadowGeometry = Geometry.MakeChild(Size, FSlateLayoutTransform(),
			FSlateRenderTransform(Basis, FVector2f(TextOrigin + FVector2D(0, 0.6 * RenderScale))), FVector2D::ZeroVector).ToPaintGeometry();
		const FPaintGeometry TextGeometry = Geometry.MakeChild(Size, FSlateLayoutTransform(),
			FSlateRenderTransform(Basis, FVector2f(TextOrigin)), FVector2D::ZeroVector).ToPaintGeometry();
		FSlateDrawElement::MakeText(DrawElements, Layer + 2,
			ShadowGeometry, Text, Font, ESlateDrawEffect::None, FLinearColor(0, 0, 0, Color.A * 0.6f) * Tint);
		FSlateDrawElement::MakeText(DrawElements, Layer + 2,
			TextGeometry, Text, Font, ESlateDrawEffect::None, Color * Tint);
	};
	// There is no center panel: the blurred world remains visible through the hole.
	const int32 Selected = GetSelectedIndex();
	for (int32 Sector = 0; Sector < SectorCount; ++Sector)
	{
		const bool bSelected = Sector == Selected;
		const float Start = static_cast<float>(FirstBoundary + Sector * SectorAngle) + HalfGap;
		const float End = static_cast<float>(FirstBoundary + (Sector + 1) * SectorAngle) - HalfGap;
		// Both idle and selected cells fade all the way to zero on a circular outside edge.
		const float IdleRadii[] = {InnerRadius, OuterRadius - 40.0f, OuterRadius - 12.0f, OuterRadius + 14.0f};
		const float IdleOpacities[] = {0.12f, 0.09f, 0.025f, 0.0f};
		for (int32 Band = 0; Band < 3; ++Band)
		{
			DrawBand(Start, End, IdleRadii[Band], IdleRadii[Band + 1],
				FLinearColor(0.025f, 0.035f, 0.03f, IdleOpacities[Band]),
				FLinearColor(0.025f, 0.035f, 0.03f, IdleOpacities[Band + 1]));
		}
		if (bSelected)
		{
			// A cool white flare at the inside edge fades out across the cell.
			const float Radii[] = {InnerRadius, InnerRadius + 5.0f, InnerRadius + 24.0f,
				InnerRadius + 58.0f, OuterRadius, OuterRadius + 14.0f};
			const float Opacities[] = {0.58f, 0.47f, 0.34f, 0.18f, 0.055f, 0.0f};
			for (int32 Band = 0; Band < 5; ++Band)
			{
				DrawBand(Start, End, Radii[Band], Radii[Band + 1],
					FLinearColor(0.86f, 0.92f, 1.0f, Opacities[Band]),
					FLinearColor(0.86f, 0.92f, 1.0f, Opacities[Band + 1]));
			}
			DrawArc(Start, End, InnerRadius + 3.0f, 0.04f, 6.0f);
			DrawArc(Start, End, InnerRadius + 1.5f, 0.10f, 3.0f);
			DrawArc(Start, End, InnerRadius + 0.5f, 0.30f, 1.5f);
		}
		DrawArc(Start, End, InnerRadius, bSelected ? 0.98f : 0.68f, 0.95f);
		DrawSpoke(Start, bSelected);
		DrawSpoke(End, bSelected);
		const FText& Label = Labels.IsValidIndex(Sector) ? Labels[Sector] : FText::GetEmpty();
		const float Middle = (Start + End) * 0.5f;
		DrawLabel(Label, FVector2D(FMath::Cos(Middle), FMath::Sin(Middle)) * (InnerRadius + 43.0f), 12,
			bSelected ? FLinearColor(0.97f, 0.99f, 0.94f) : FLinearColor(0.50f, 0.59f, 0.56f, 0.85f), true);
	}
	if (Labels.IsValidIndex(Selected)) DrawLabel(Labels[Selected], FVector2D::ZeroVector, 12, FLinearColor(0.97f, 0.99f, 0.92f), false);
}
