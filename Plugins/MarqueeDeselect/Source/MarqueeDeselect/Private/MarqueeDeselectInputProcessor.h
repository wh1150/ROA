#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class SLevelViewport;
class SWidget;

/**
 * Ctrl + Win + left-drag removes selected actors inside the rectangle in a perspective level viewport.
 */
class FMarqueeDeselectInputProcessor : public IInputProcessor
{
public:
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("MarqueeDeselect"); }

	void Cancel();

private:
	FIntPoint ToPixel(const FVector2D& ScreenPos) const;
	FVector2D ToLocal(const FVector2D& ScreenPos) const;
	void ShowOverlay();
	void HideOverlay();

	TWeakPtr<SLevelViewport> Viewport;
	TSharedPtr<SWidget> Overlay;
	FVector2D StartScreen = FVector2D::ZeroVector;
	FVector2D CurrentScreen = FVector2D::ZeroVector;
	bool bPressed = false;
	bool bDragging = false;
};
