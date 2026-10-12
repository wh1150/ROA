#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class SLevelViewport;
class SWidget;

/**
 * Ctrl + left-drag in a perspective level viewport -> removes the selected actors inside the rectangle from the selection.
 * The engine hard-codes Ctrl + left-drag as "move the selection" (MouseDeltaTracker), so the gesture is taken over here,
 * before the viewport sees it. A Ctrl + left click (no drag) still toggles the actor under the cursor.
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
	void ToggleActorUnderCursor() const;

	TWeakPtr<SLevelViewport> Viewport;
	TSharedPtr<SWidget> Overlay;
	FVector2D StartScreen = FVector2D::ZeroVector;
	FVector2D CurrentScreen = FVector2D::ZeroVector;
	bool bPressed = false;
	bool bDragging = false;
};
