#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class AActor;
class FBlueprintEditor;
class SEditorViewport;
class SWidget;

// Uses the viewport's visible hit proxies and the Blueprint component tree selection.
class FBlueprintMeshSelectionInputProcessor : public IInputProcessor
{
public:
	virtual void Tick(float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("BlueprintMeshSelection"); }
	void Cancel();

private:
	enum class ESelectionMode { Replace, Add, Remove };
	bool FindViewport(FSlateApplication& SlateApp, const FVector2D& Position);
	FVector2D ToLocal(const FVector2D& Position) const;
	FIntPoint ToPixel(const FVector2D& Position) const;
	void ShowOverlay();
	void ApplySelection(bool bRectangle);

	TWeakPtr<FBlueprintEditor> BlueprintEditor;
	TWeakPtr<SEditorViewport> Viewport;
	TWeakObjectPtr<AActor> PreviewActor;
	TSharedPtr<SWidget> Overlay;
	FVector2D StartScreen = FVector2D::ZeroVector;
	FVector2D CurrentScreen = FVector2D::ZeroVector;
	ESelectionMode Mode = ESelectionMode::Replace;
	bool bPressed = false;
	bool bDragging = false;
	bool bClickOnly = false;
	bool bToggleClick = false;
};
