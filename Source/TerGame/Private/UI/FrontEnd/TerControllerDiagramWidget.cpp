#include "UI/FrontEnd/TerControllerDiagramWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputSubsystem.h"
#include "Components/SizeBox.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerControllerDiagramWidget)

namespace
{
	/** Drawing height as a fraction of its width. */
	constexpr float DrawingAspect = 0.62f;

	struct FBezier { FVector2f P0, P1, P2, P3; };

	/** Right half of a DualSense-style silhouette seen slightly from above, top center to bottom center (normalized). */
	const FBezier BodyRightHalf[] = {
		{{0.50f, 0.17f}, {0.56f, 0.17f}, {0.62f, 0.17f}, {0.66f, 0.17f}},
		{{0.66f, 0.17f}, {0.70f, 0.17f}, {0.75f, 0.14f}, {0.80f, 0.15f}},
		{{0.80f, 0.15f}, {0.87f, 0.16f}, {0.90f, 0.22f}, {0.92f, 0.30f}},
		{{0.92f, 0.30f}, {0.95f, 0.40f}, {0.99f, 0.55f}, {0.985f, 0.70f}},
		{{0.985f, 0.70f}, {0.985f, 0.86f}, {0.96f, 0.97f}, {0.92f, 0.98f}},
		{{0.92f, 0.98f}, {0.87f, 0.995f}, {0.83f, 0.96f}, {0.80f, 0.90f}},
		{{0.80f, 0.90f}, {0.77f, 0.82f}, {0.73f, 0.72f}, {0.68f, 0.70f}},
		{{0.68f, 0.70f}, {0.62f, 0.68f}, {0.56f, 0.68f}, {0.50f, 0.68f}}};

	void AppendBezier(TArray<FVector2f>& Points, const FBezier& Curve, const TFunctionRef<FVector2f(FVector2f)> ToLocal, const bool bMirror)
	{
		const auto Map = [&](FVector2f P) { return ToLocal(bMirror ? FVector2f(1.f - P.X, P.Y) : P); };
		constexpr int32 Steps = 16;
		for (int32 Step = Points.IsEmpty() ? 0 : 1; Step <= Steps; ++Step)
		{
			const float T = static_cast<float>(Step) / Steps;
			const float U = 1.f - T;
			const FVector2f P = Curve.P0 * (U * U * U) + Curve.P1 * (3.f * U * U * T) + Curve.P2 * (3.f * U * T * T) + Curve.P3 * (T * T * T);
			Points.Add(Map(P));
		}
	}

	FSlateBrush MakeShapeBrush(const FLinearColor& Fill, const FLinearColor& Outline, const bool bRound, const float Thickness)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(4.f, 4.f, 4.f, 4.f), FSlateColor(Outline), Thickness);
		Brush.OutlineSettings.RoundingType = bRound ? ESlateBrushRoundingType::HalfHeightRadius : ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}
}

UTerControllerDiagramWidget::UTerControllerDiagramWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	LabelFont = FCoreStyle::GetDefaultFontStyle("Regular", 18);
	GlyphFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	SetIsFocusable(true);
	SetVisibilityInternal(ESlateVisibility::Visible);
	RebuildShapes();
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

void UTerControllerDiagramWidget::RebuildShapes()
{
	Shapes.Reset();
	const bool bPlayStation = Layout == ETerControllerLayout::PlayStation;
	const bool bNintendo = Layout == ETerControllerLayout::Nintendo;
	const auto Add = [this](const FKey& Key, float X, float Y, float W, float H, bool bRound, const TCHAR* Glyph, float Angle = 0.f)
	{
		Shapes.Add({Key, FVector2f(X, Y), FVector2f(W, H), bRound, Angle, Glyph});
	};
	// Offsets given in controller widths, converted to normalized drawing height.
	const auto Down = [](float WidthUnits) { return WidthUnits / DrawingAspect; };

	// Triggers first so the shoulder buttons in front of them hide their lower edge.
	Add(EKeys::Gamepad_LeftTrigger, 0.205f, 0.075f, 0.15f, 0.075f, false, bPlayStation ? TEXT("L2") : bNintendo ? TEXT("ZL") : TEXT("LT"), -10.f);
	Add(EKeys::Gamepad_RightTrigger, 0.795f, 0.075f, 0.15f, 0.075f, false, bPlayStation ? TEXT("R2") : bNintendo ? TEXT("ZR") : TEXT("RT"), 10.f);
	Add(EKeys::Gamepad_LeftShoulder, 0.21f, 0.155f, 0.21f, 0.05f, true, bPlayStation ? TEXT("L1") : bNintendo ? TEXT("L") : TEXT("LB"), -10.f);
	Add(EKeys::Gamepad_RightShoulder, 0.79f, 0.155f, 0.21f, 0.05f, true, bPlayStation ? TEXT("R1") : bNintendo ? TEXT("R") : TEXT("RB"), 10.f);

	// PlayStation has both sticks low and the D-pad high; Xbox and Nintendo offset the left stick high.
	const FVector2f LeftStick = bPlayStation ? FVector2f(0.385f, 0.63f) : FVector2f(0.29f, 0.40f);
	const FVector2f RightStick = bPlayStation ? FVector2f(0.615f, 0.63f) : FVector2f(0.61f, 0.62f);
	const FVector2f DPad = bPlayStation ? FVector2f(0.25f, 0.42f) : FVector2f(0.39f, 0.62f);
	const FVector2f Face = bPlayStation ? FVector2f(0.75f, 0.42f) : FVector2f(0.71f, 0.40f);
	Add(EKeys::Gamepad_LeftThumbstick, LeftStick.X, LeftStick.Y, 0.115f, 0.115f, true, TEXT(""));
	Add(EKeys::Gamepad_RightThumbstick, RightStick.X, RightStick.Y, 0.115f, 0.115f, true, TEXT(""));
	Add(EKeys::Gamepad_DPad_Up, DPad.X, DPad.Y - Down(0.045f), 0.036f, 0.042f, false, TEXT(""));
	Add(EKeys::Gamepad_DPad_Down, DPad.X, DPad.Y + Down(0.045f), 0.036f, 0.042f, false, TEXT(""));
	Add(EKeys::Gamepad_DPad_Left, DPad.X - 0.045f, DPad.Y, 0.042f, 0.036f, false, TEXT(""));
	Add(EKeys::Gamepad_DPad_Right, DPad.X + 0.045f, DPad.Y, 0.042f, 0.036f, false, TEXT(""));
	// Glyphs follow the physical position Unreal reports (FaceButton_Bottom = A on Xbox, B on Nintendo).
	Add(EKeys::Gamepad_FaceButton_Top, Face.X, Face.Y - Down(0.055f), 0.048f, 0.048f, true, bPlayStation ? TEXT("PS_Triangle") : bNintendo ? TEXT("X") : TEXT("Y"));
	Add(EKeys::Gamepad_FaceButton_Bottom, Face.X, Face.Y + Down(0.055f), 0.048f, 0.048f, true, bPlayStation ? TEXT("PS_Cross") : bNintendo ? TEXT("B") : TEXT("A"));
	Add(EKeys::Gamepad_FaceButton_Left, Face.X - 0.055f, Face.Y, 0.048f, 0.048f, true, bPlayStation ? TEXT("PS_Square") : bNintendo ? TEXT("Y") : TEXT("X"));
	Add(EKeys::Gamepad_FaceButton_Right, Face.X + 0.055f, Face.Y, 0.048f, 0.048f, true, bPlayStation ? TEXT("PS_Circle") : bNintendo ? TEXT("A") : TEXT("B"));
	if (bPlayStation)
	{
		Add(FKey(), 0.50f, 0.30f, 0.30f, 0.15f, false, TEXT(""));   // touchpad
		Add(EKeys::Gamepad_Special_Left, 0.315f, 0.26f, 0.018f, 0.045f, true, TEXT(""));
		Add(EKeys::Gamepad_Special_Right, 0.685f, 0.26f, 0.018f, 0.045f, true, TEXT(""));
		Add(FKey(), 0.50f, 0.53f, 0.03f, 0.03f, true, TEXT(""));    // PS button
		Add(FKey(), 0.50f, 0.585f, 0.04f, 0.012f, true, TEXT(""));  // mic
	}
	else
	{
		Add(EKeys::Gamepad_Special_Left, 0.43f, 0.38f, 0.034f, 0.024f, false, bNintendo ? TEXT("-") : TEXT(""));
		Add(EKeys::Gamepad_Special_Right, 0.57f, 0.38f, 0.034f, 0.024f, false, bNintendo ? TEXT("+") : TEXT(""));
		Add(FKey(), 0.50f, 0.26f, 0.045f, 0.045f, true, TEXT("")); // guide/home button
	}
}

void UTerControllerDiagramWidget::SetControllerLayout(const ETerControllerLayout InLayout)
{
	if (Layout == InLayout) { return; }
	Layout = InLayout;
	RebuildShapes();
	SetBindings(TArray<FTerControllerBindingEntry>(Bindings));
}

const UTerControllerDiagramWidget::FButtonShape* UTerControllerDiagramWidget::FindShape(const FKey& Key) const
{
	return Key.IsValid() ? Shapes.FindByPredicate([&Key](const FButtonShape& Shape) { return Shape.Key == Key; }) : nullptr;
}

float UTerControllerDiagramWidget::GetOrderY(const FButtonShape& Shape) const
{
	return Shape.Center.Y;
}

bool UTerControllerDiagramWidget::IsLeftColumn(const FButtonShape& Shape) const
{
	return Shape.Center.X < 0.5f;
}

void UTerControllerDiagramWidget::SetBindings(const TArray<FTerControllerBindingEntry>& InBindings)
{
	const FTerControllerBindingEntry* Previous = GetSelectedBinding();
	const FName PreviousMapping = Previous ? Previous->MappingName : NAME_None;
	const FKey PreviousKey = Previous ? Previous->Key : FKey();
	Bindings = InBindings;
	LabelRects.Reset();

	// Same ordering as the painted columns: left then right, each top to bottom.
	NavigationOrder.Reset();
	for (const bool bLeft : {true, false})
	{
		TArray<int32> Side;
		for (int32 Index = 0; Index < Bindings.Num(); ++Index)
		{
			const FButtonShape* Shape = FindShape(Bindings[Index].Key);
			if (Shape && IsLeftColumn(*Shape) == bLeft) { Side.Add(Index); }
		}
		Side.StableSort([this](const int32 A, const int32 B) { return GetOrderY(*FindShape(Bindings[A].Key)) < GetOrderY(*FindShape(Bindings[B].Key)); });
		NavigationOrder.Append(Side);
	}

	// Keep the selection on the same action across rebuilds (e.g. after a rebind).
	SelectedIndex = NavigationOrder.IsEmpty() ? INDEX_NONE : NavigationOrder[0];
	for (const int32 Index : NavigationOrder)
	{
		if (Bindings[Index].MappingName == PreviousMapping && (PreviousMapping != NAME_None || Bindings[Index].Key == PreviousKey))
		{
			SelectedIndex = Index;
			break;
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

const FTerControllerBindingEntry* UTerControllerDiagramWidget::GetSelectedBinding() const
{
	return Bindings.IsValidIndex(SelectedIndex) ? &Bindings[SelectedIndex] : nullptr;
}

void UTerControllerDiagramWidget::SelectBinding(const int32 BindingIndex)
{
	if (!NavigationOrder.Contains(BindingIndex) || BindingIndex == SelectedIndex) { return; }
	SelectedIndex = BindingIndex;
	Invalidate(EInvalidateWidgetReason::Paint);
	OnBindingSelected.Broadcast(SelectedIndex);
}

void UTerControllerDiagramWidget::SelectFirst()
{
	if (!NavigationOrder.IsEmpty()) { SelectBinding(NavigationOrder[0]); }
}

void UTerControllerDiagramWidget::SelectLast()
{
	if (!NavigationOrder.IsEmpty()) { SelectBinding(NavigationOrder.Last()); }
}

int32 UTerControllerDiagramWidget::FindLabelAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const
{
	const FVector2f Local = FVector2f(Geometry.AbsoluteToLocal(ScreenPosition));
	for (int32 Index = 0; Index < LabelRects.Num(); ++Index)
	{
		if (LabelRects[Index].IsValid() && LabelRects[Index].ContainsPoint(Local)) { return Index; }
	}
	return INDEX_NONE;
}

FReply UTerControllerDiagramWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!InKeyEvent.IsRepeat() && FSlateApplication::Get().GetNavigationActionFromKey(InKeyEvent) == EUINavigationAction::Accept
		&& Bindings.IsValidIndex(SelectedIndex))
	{
		OnBindingActivated.Broadcast(SelectedIndex);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FNavigationReply UTerControllerDiagramWidget::NativeOnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply)
{
	const int32 Position = NavigationOrder.IndexOfByKey(SelectedIndex);
	switch (InNavigationEvent.GetNavigationType())
	{
	case EUINavigation::Up:
		// The first and last labels hand navigation back to the owner's rules (previous/next row).
		if (Position > 0) { SelectBinding(NavigationOrder[Position - 1]); return FNavigationReply::Stop(); }
		break;
	case EUINavigation::Down:
		if (Position != INDEX_NONE && Position + 1 < NavigationOrder.Num()) { SelectBinding(NavigationOrder[Position + 1]); return FNavigationReply::Stop(); }
		break;
	case EUINavigation::Left:
	case EUINavigation::Right:
	{
		// Jump to the label at the closest height in the other column.
		const FButtonShape* Current = GetSelectedBinding() ? FindShape(GetSelectedBinding()->Key) : nullptr;
		const bool bWantLeft = InNavigationEvent.GetNavigationType() == EUINavigation::Left;
		if (Current && IsLeftColumn(*Current) != bWantLeft)
		{
			const float CurrentY = LabelRects.IsValidIndex(SelectedIndex) ? LabelRects[SelectedIndex].GetCenter().Y : GetOrderY(*Current);
			int32 Best = INDEX_NONE;
			float BestDistance = TNumericLimits<float>::Max();
			for (const int32 Index : NavigationOrder)
			{
				const FButtonShape* Shape = FindShape(Bindings[Index].Key);
				if (IsLeftColumn(*Shape) != bWantLeft) { continue; }
				const float Y = LabelRects.IsValidIndex(Index) ? LabelRects[Index].GetCenter().Y : GetOrderY(*Shape);
				if (FMath::Abs(Y - CurrentY) < BestDistance) { BestDistance = FMath::Abs(Y - CurrentY); Best = Index; }
			}
			if (Best != INDEX_NONE) { SelectBinding(Best); }
		}
		return FNavigationReply::Stop();
	}
	default:
		break;
	}
	return Super::NativeOnNavigation(MyGeometry, InNavigationEvent, InDefaultReply);
}

FReply UTerControllerDiagramWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const int32 Hovered = FindLabelAt(InGeometry, InMouseEvent.GetScreenSpacePosition());
	if (Hovered != INDEX_NONE) { SelectBinding(Hovered); }
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UTerControllerDiagramWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// CommonUI turns gamepad Accept into a click at the focused widget, so treat it as Accept on the selected label.
	const UCommonInputSubsystem* CommonInput = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr;
	if (CommonInput && CommonInput->GetIsGamepadSimulatedClick() && Bindings.IsValidIndex(SelectedIndex))
	{
		OnBindingActivated.Broadcast(SelectedIndex);
		return FReply::Handled();
	}
	const int32 Clicked = InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		? FindLabelAt(InGeometry, InMouseEvent.GetScreenSpacePosition()) : INDEX_NONE;
	if (Clicked == INDEX_NONE) { return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent); }
	SelectBinding(Clicked);
	OnBindingActivated.Broadcast(Clicked);
	return FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

FReply UTerControllerDiagramWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	bFocused = true;
	Invalidate(EInvalidateWidgetReason::Paint);
	return Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}

void UTerControllerDiagramWidget::NativeOnFocusLost(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusLost(InFocusEvent);
	bFocused = false;
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UTerControllerDiagramWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	if (Size.X <= 0.f || Size.Y <= 0.f) { return LayerId; }

	// Centered drawing, as large as the label columns allow.
	const float Width = FMath::Min(Size.X * ControllerWidthFraction, Size.Y * 0.96f / DrawingAspect);
	const float Height = Width * DrawingAspect;
	const FVector2f Origin((Size.X - Width) * 0.5f, (Size.Y - Height) * 0.5f);
	const auto ToLocal = [&](FVector2f P) { return FVector2f(Origin.X + P.X * Width, Origin.Y + P.Y * Height); };
	const auto ShapeCenter = [&](const FButtonShape& Shape) { return ToLocal(Shape.Center); };
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();
	const float Stroke = FMath::Max(1.5f, Width * 0.005f);

	// Silhouette.
	TArray<FVector2f> Outline;
	for (const FBezier& Curve : BodyRightHalf) { AppendBezier(Outline, Curve, ToLocal, false); }
	for (int32 Index = UE_ARRAY_COUNT(BodyRightHalf) - 1; Index >= 0; --Index)
	{
		const FBezier& Curve = BodyRightHalf[Index];
		AppendBezier(Outline, {Curve.P3, Curve.P2, Curve.P1, Curve.P0}, ToLocal, true);
	}
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Paint, Outline, ESlateDrawEffect::None, OutlineColor * Tint, true, Stroke);

	// Buttons: bound buttons are lightly filled; the selected action's button takes the accent.
	TSet<FKey> BoundKeys;
	for (const int32 Index : NavigationOrder) { BoundKeys.Add(Bindings[Index].Key); }
	const FKey SelectedKey = bFocused && Bindings.IsValidIndex(SelectedIndex) ? Bindings[SelectedIndex].Key : FKey();
	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (const FButtonShape& Shape : Shapes)
	{
		const FVector2f PixelSize = Shape.Size * Width;
		const FVector2f TopLeft = ShapeCenter(Shape) - PixelSize * 0.5f;
		const bool bSelected = Shape.Key.IsValid() && Shape.Key == SelectedKey;
		const FLinearColor Fill = bSelected ? SelectedColor : BoundKeys.Contains(Shape.Key) ? BoundButtonColor : FLinearColor::Transparent;
		const FPaintGeometry ShapeGeometry = AllottedGeometry.ToPaintGeometry(PixelSize, FSlateLayoutTransform(TopLeft),
			FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Shape.Angle))));
		const FSlateBrush Base = MakeShapeBrush(BodyFillColor, FLinearColor::Transparent, Shape.bRound, 0.f);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ShapeGeometry, &Base, ESlateDrawEffect::None, BodyFillColor * Tint);
		const FSlateBrush Brush = MakeShapeBrush(Fill, bSelected ? SelectedColor : OutlineColor, Shape.bRound, Stroke);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ShapeGeometry, &Brush, ESlateDrawEffect::None, Fill * Tint);
		if (Shape.Key == EKeys::Gamepad_LeftThumbstick || Shape.Key == EKeys::Gamepad_RightThumbstick)
		{
			// Stick cap ring.
			const FVector2f CapSize = PixelSize * 0.6f;
			const FSlateBrush Cap = MakeShapeBrush(FLinearColor::Transparent, OutlineColor, true, Stroke);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(CapSize, FSlateLayoutTransform(ShapeCenter(Shape) - CapSize * 0.5f)),
				&Cap, ESlateDrawEffect::None, FLinearColor::Transparent);
		}
		const FLinearColor GlyphColor = (bSelected ? FLinearColor::White : OutlineColor) * Tint;
		if (Shape.Glyph.StartsWith(TEXT("PS_")))
		{
			// PlayStation symbols drawn as strokes.
			const FVector2f C = ShapeCenter(Shape);
			const float R = PixelSize.X * 0.24f;
			TArray<FVector2f> Symbol;
			if (Shape.Glyph == TEXT("PS_Triangle")) { Symbol = {C + FVector2f(0.f, -R), C + FVector2f(R, R * 0.8f), C + FVector2f(-R, R * 0.8f), C + FVector2f(0.f, -R)}; }
			else if (Shape.Glyph == TEXT("PS_Square")) { Symbol = {C + FVector2f(-R, -R), C + FVector2f(R, -R), C + FVector2f(R, R), C + FVector2f(-R, R), C + FVector2f(-R, -R)}; }
			else if (Shape.Glyph == TEXT("PS_Circle")) { for (int32 Step = 0; Step <= 20; ++Step) { const float A = 2.f * PI * Step / 20.f; Symbol.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); } }
			else
			{
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, Paint, TArray<FVector2f>{C + FVector2f(-R, -R), C + FVector2f(R, R)}, ESlateDrawEffect::None, GlyphColor, true, Stroke);
				Symbol = {C + FVector2f(R, -R), C + FVector2f(-R, R)};
			}
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, Paint, Symbol, ESlateDrawEffect::None, GlyphColor, true, Stroke);
		}
		else if (!Shape.Glyph.IsEmpty())
		{
			const FVector2f GlyphSize = FVector2f(FontMeasure->Measure(Shape.Glyph, GlyphFont));
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(GlyphSize, FSlateLayoutTransform(ShapeCenter(Shape) - GlyphSize * 0.5f)),
				Shape.Glyph, GlyphFont, ESlateDrawEffect::None, GlyphColor);
		}
	}

	// Labels per column, top to bottom, pushed apart so rows never overlap.
	struct FPlacedLabel { int32 Index; FVector2f Anchor; float LabelY; };
	TArray<FPlacedLabel> Left;
	TArray<FPlacedLabel> Right;
	for (const int32 Index : NavigationOrder)
	{
		const FButtonShape* Shape = FindShape(Bindings[Index].Key);
		// Lines meet the button edge facing their column so the glyph stays readable.
		const bool bLeftColumn = IsLeftColumn(*Shape);
		const FVector2f Anchor = ShapeCenter(*Shape) + FVector2f((bLeftColumn ? -0.5f : 0.5f) * Shape->Size.X * Width, 0.f);
		(bLeftColumn ? Left : Right).Add({Index, Anchor, Anchor.Y});
	}
	LabelRects.Init(FSlateRect(), Bindings.Num());
	const float LineHeight = FMath::Max(LabelSpacing, static_cast<float>(FontMeasure->GetMaxCharacterHeight(LabelFont)) + 8.f);
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const auto PlaceColumn = [&](TArray<FPlacedLabel>& Labels, bool bLeft)
	{
		Labels.StableSort([](const FPlacedLabel& A, const FPlacedLabel& B) { return A.Anchor.Y < B.Anchor.Y; });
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
		const float ElbowX = bLeft ? Origin.X - 16.f : Origin.X + Width + 16.f;
		const float LabelEdgeX = bLeft ? ElbowX - 24.f : ElbowX + 24.f;
		for (const FPlacedLabel& Label : Labels)
		{
			const FTerControllerBindingEntry& Binding = Bindings[Label.Index];
			const bool bSelected = bFocused && Label.Index == SelectedIndex;
			const FLinearColor Line = (bSelected ? SelectedColor : LineColor) * Tint;
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, Paint, TArray<FVector2f>{Label.Anchor, FVector2f(ElbowX, Label.LabelY), FVector2f(LabelEdgeX, Label.LabelY)},
				ESlateDrawEffect::None, Line, true, bSelected ? 2.5f : 1.5f);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4,
				AllottedGeometry.ToPaintGeometry(FVector2f(6.f, 6.f), FSlateLayoutTransform(Label.Anchor - FVector2f(3.f, 3.f))), WhiteBrush, ESlateDrawEffect::None, Line);

			const FString Text = Binding.Label.ToString();
			const FVector2f TextSize = FVector2f(FontMeasure->Measure(Text, LabelFont));
			const float TextX = bLeft ? LabelEdgeX - 16.f - TextSize.X : LabelEdgeX + 16.f;
			const FVector2f PlateOrigin(TextX - 8.f, Label.LabelY - LineHeight * 0.5f + 2.f);
			const FVector2f PlateSize(TextSize.X + 16.f, LineHeight - 4.f);
			LabelRects[Label.Index] = FSlateRect(PlateOrigin, PlateOrigin + PlateSize);
			if (bSelected)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4,
					AllottedGeometry.ToPaintGeometry(PlateSize, FSlateLayoutTransform(PlateOrigin)), WhiteBrush, ESlateDrawEffect::None, SelectedColor * Tint);
			}
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 5,
				AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2f(TextX, Label.LabelY - TextSize.Y * 0.5f))),
				Text, LabelFont, ESlateDrawEffect::None, (Binding.bLocked && !bSelected ? LockedLabelColor : LabelColor) * Tint);
		}
	};
	PlaceColumn(Left, true);
	PlaceColumn(Right, false);
	return LayerId + 5;
}
