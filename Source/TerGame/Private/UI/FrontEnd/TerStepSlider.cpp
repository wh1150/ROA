#include "UI/FrontEnd/TerStepSlider.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerStepSlider)

UTerStepSlider::UTerStepSlider(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
	SetVisibilityInternal(ESlateVisibility::Visible);
	SegmentBrush.DrawAs = ESlateBrushDrawType::Box;
	SegmentBrush.SetResourceObject(nullptr);
}

TSharedRef<SWidget> UTerStepSlider::RebuildWidget()
{
	// Native-only slider: a size box reserves the painted area when no designer tree exists.
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StepSliderBounds"));
		Bounds->SetMinDesiredWidth(DesiredSize.X);
		Bounds->SetMinDesiredHeight(DesiredSize.Y);
		WidgetTree->RootWidget = Bounds;
	}
	return Super::RebuildWidget();
}

int32 UTerStepSlider::StepFromLocalX(const float LocalX, const float Width, const int32 InNumSteps)
{
	if (Width <= 0.f || InNumSteps <= 0) { return 0; }
	// The cursor over pip N fills up to N; the leading edge of the first pip selects 0.
	const float SegmentWidth = Width / InNumSteps;
	if (LocalX < SegmentWidth * 0.35f) { return 0; }
	return FMath::Clamp(FMath::CeilToInt(LocalX / SegmentWidth), 0, InNumSteps);
}

int32 UTerStepSlider::ValueToStep(const float InValue) const
{
	const float Range = MaxValue - MinValue;
	const float Alpha = FMath::IsNearlyZero(Range) ? 0.f : (InValue - MinValue) / Range;
	return FMath::Clamp(FMath::RoundToInt(Alpha * NumSteps), 0, NumSteps);
}

void UTerStepSlider::SetValue(const float InValue)
{
	Step = ValueToStep(InValue);
	Invalidate(EInvalidateWidgetReason::Paint);
}

float UTerStepSlider::GetValue() const
{
	return FMath::Lerp(MinValue, MaxValue, NumSteps > 0 ? static_cast<float>(Step) / NumSteps : 0.f);
}

void UTerStepSlider::SetStep(const int32 InStep, const bool bBroadcast)
{
	const int32 Clamped = FMath::Clamp(InStep, 0, NumSteps);
	if (Clamped == Step) { return; }
	Step = Clamped;
	Invalidate(EInvalidateWidgetReason::Paint);
	if (bBroadcast) { OnValueChanged.Broadcast(GetValue()); }
}

void UTerStepSlider::CommitStep(const int32 NewStep)
{
	SetStep(NewStep, true);
}

int32 UTerStepSlider::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	if (NumSteps <= 0 || Size.X <= 0.f || Size.Y <= 0.f) { return LayerId; }

	const FSlateBrush* Brush = SegmentBrush.GetResourceObject() ? &SegmentBrush : FCoreStyle::Get().GetBrush("WhiteBrush");
	const float SegmentWidth = (Size.X - SegmentGap * (NumSteps - 1)) / NumSteps;
	const bool bEnabled = bParentEnabled && GetIsEnabled();
	const int32 PreviewLimit = PreviewStep == INDEX_NONE ? Step : PreviewStep;
	for (int32 Index = 0; Index < NumSteps; ++Index)
	{
		const bool bFilled = Index < Step;
		const bool bPreview = !bFilled && Index < PreviewLimit;
		const bool bPreviewDrop = bFilled && Index >= PreviewLimit;
		FLinearColor Color = bPreview ? PreviewColor : bFilled ? (bPreviewDrop ? PreviewColor : FilledColor) : EmptyColor;
		if (!bEnabled) { Color.A *= 0.4f; }
		const FVector2f Offset((SegmentWidth + SegmentGap) * Index, 0.f);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(SegmentWidth, Size.Y), FSlateLayoutTransform(Offset)),
			Brush, ESlateDrawEffect::None, Color * InWidgetStyle.GetColorAndOpacityTint());
	}
	if (bFocused)
	{
		const TArray<FVector2f> Outline{FVector2f(-2.f, -2.f), FVector2f(Size.X + 2.f, -2.f), FVector2f(Size.X + 2.f, Size.Y + 2.f),
			FVector2f(-2.f, Size.Y + 2.f), FVector2f(-2.f, -2.f)};
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Outline,
			ESlateDrawEffect::None, FocusOutlineColor * InWidgetStyle.GetColorAndOpacityTint(), true, 2.f);
	}
	return LayerId + 2;
}

FReply UTerStepSlider::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	const int32 Hovered = StepFromLocalX(Local.X, InGeometry.GetLocalSize().X, NumSteps);
	if (bDragging)
	{
		PreviewStep = INDEX_NONE;
		CommitStep(Hovered);
		return FReply::Handled();
	}
	if (Hovered != PreviewStep)
	{
		PreviewStep = Hovered;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UTerStepSlider::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !GetIsEnabled())
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	bDragging = true;
	PreviewStep = INDEX_NONE;
	CommitStep(StepFromLocalX(Local.X, InGeometry.GetLocalSize().X, NumSteps));
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UTerStepSlider::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bDragging && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDragging = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void UTerStepSlider::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	OnInteractionChanged.Broadcast(this, true);
}

void UTerStepSlider::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	if (!bDragging)
	{
		PreviewStep = INDEX_NONE;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	if (!bFocused) { OnInteractionChanged.Broadcast(this, false); }
}

FNavigationReply UTerStepSlider::NativeOnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply)
{
	const EUINavigation Direction = InNavigationEvent.GetNavigationType();
	if (GetIsEnabled() && (Direction == EUINavigation::Left || Direction == EUINavigation::Right))
	{
		CommitStep(Step + (Direction == EUINavigation::Right ? 1 : -1));
		return FNavigationReply::Stop();
	}
	return Super::NativeOnNavigation(MyGeometry, InNavigationEvent, InDefaultReply);
}

FReply UTerStepSlider::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	bFocused = true;
	Invalidate(EInvalidateWidgetReason::Paint);
	OnInteractionChanged.Broadcast(this, true);
	return Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}

void UTerStepSlider::NativeOnFocusLost(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusLost(InFocusEvent);
	bFocused = false;
	Invalidate(EInvalidateWidgetReason::Paint);
	if (!IsHovered()) { OnInteractionChanged.Broadcast(this, false); }
}
