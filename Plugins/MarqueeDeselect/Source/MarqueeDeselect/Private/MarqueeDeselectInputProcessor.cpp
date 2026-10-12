#include "MarqueeDeselectInputProcessor.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "ILevelEditor.h"
#include "LevelEditor.h"
#include "LevelEditorViewport.h"
#include "MarqueeDeselectLibrary.h"
#include "MarqueeDeselectSettings.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "Slate/SceneViewport.h"
#include "SLevelViewport.h"
#include "Styling/AppStyle.h"
#include "UnrealWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SCanvas.h"

#define LOCTEXT_NAMESPACE "MarqueeDeselect"

namespace MarqueeDeselect
{
	/** Perspective level viewport whose scene viewport is under the cursor, or null. */
	static TSharedPtr<SLevelViewport> FindPerspectiveViewportAt(const FVector2D& ScreenPos)
	{
		FLevelEditorModule* LevelEditorModule = FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor"));
		TSharedPtr<ILevelEditor> LevelEditor = LevelEditorModule ? LevelEditorModule->GetFirstLevelEditor() : nullptr;
		if (!LevelEditor.IsValid())
		{
			return nullptr;
		}
		for (const TSharedPtr<SLevelViewport>& Candidate : LevelEditor->GetViewports())
		{
			if (!Candidate.IsValid() || !Candidate->GetLevelViewportClient().IsPerspective())
			{
				continue;
			}
			TSharedPtr<FSceneViewport> SceneViewport = Candidate->GetSceneViewport();
			if (SceneViewport.IsValid() && SceneViewport->GetCachedGeometry().IsUnderLocation(ScreenPos))
			{
				return Candidate;
			}
		}
		return nullptr;
	}
}

FVector2D FMarqueeDeselectInputProcessor::ToLocal(const FVector2D& ScreenPos) const
{
	TSharedPtr<SLevelViewport> Pinned = Viewport.Pin();
	TSharedPtr<FSceneViewport> SceneViewport = Pinned.IsValid() ? Pinned->GetSceneViewport() : nullptr;
	return SceneViewport.IsValid() ? FVector2D(SceneViewport->GetCachedGeometry().AbsoluteToLocal(ScreenPos)) : FVector2D::ZeroVector;
}

FIntPoint FMarqueeDeselectInputProcessor::ToPixel(const FVector2D& ScreenPos) const
{
	TSharedPtr<SLevelViewport> Pinned = Viewport.Pin();
	TSharedPtr<FSceneViewport> SceneViewport = Pinned.IsValid() ? Pinned->GetSceneViewport() : nullptr;
	if (!SceneViewport.IsValid())
	{
		return FIntPoint::ZeroValue;
	}
	const FGeometry& Geometry = SceneViewport->GetCachedGeometry();
	const FVector2D LocalSize = Geometry.GetLocalSize();
	const FIntPoint PixelSize = SceneViewport->GetSizeXY();
	const FVector2D Local = Geometry.AbsoluteToLocal(ScreenPos);
	const double ScaleX = LocalSize.X > 0 ? PixelSize.X / LocalSize.X : 1.0;
	const double ScaleY = LocalSize.Y > 0 ? PixelSize.Y / LocalSize.Y : 1.0;
	return FIntPoint(FMath::RoundToInt(Local.X * ScaleX), FMath::RoundToInt(Local.Y * ScaleY));
}

bool FMarqueeDeselectInputProcessor::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	const UMarqueeDeselectSettings* Settings = GetDefault<UMarqueeDeselectSettings>();
	const FModifierKeysState Mods = MouseEvent.GetModifierKeys();
	if (!Settings->bEnabled || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton
		|| !Mods.IsControlDown() || Mods.IsAltDown() || Mods.IsShiftDown()
		|| !GEditor || GEditor->PlayWorld || SlateApp.AnyMenusVisible())
	{
		return false;
	}

	TSharedPtr<SLevelViewport> Hit = MarqueeDeselect::FindPerspectiveViewportAt(MouseEvent.GetScreenSpacePosition());
	if (!Hit.IsValid())
	{
		return false;
	}
	Viewport = Hit;

	// Starting on a gizmo handle keeps the engine behaviour (dragging the gizmo).
	const FIntPoint Pixel = ToPixel(MouseEvent.GetScreenSpacePosition());
	TSharedPtr<FSceneViewport> SceneViewport = Hit->GetSceneViewport();
	if (HHitProxy* HitProxy = SceneViewport->GetHitProxy(Pixel.X, Pixel.Y))
	{
		if (HitProxy->IsA(HWidgetAxis::StaticGetType()))
		{
			Viewport.Reset();
			return false;
		}
	}

	bPressed = true;
	bDragging = false;
	StartScreen = CurrentScreen = MouseEvent.GetScreenSpacePosition();
	return true;
}

bool FMarqueeDeselectInputProcessor::HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		return false;
	}
	if (!Viewport.IsValid())
	{
		Cancel();
		return false;
	}
	CurrentScreen = MouseEvent.GetScreenSpacePosition();
	if (!bDragging && FVector2D::Distance(StartScreen, CurrentScreen) > GetDefault<UMarqueeDeselectSettings>()->DragThreshold)
	{
		bDragging = true;
		ShowOverlay();
	}
	return true;
}

bool FMarqueeDeselectInputProcessor::HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	if (!bPressed || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return false;
	}
	CurrentScreen = MouseEvent.GetScreenSpacePosition();
	if (TSharedPtr<SLevelViewport> Pinned = Viewport.Pin())
	{
		if (bDragging)
		{
			UMarqueeDeselectLibrary::DeselectInRect(Pinned->GetLevelViewportClient(), ToPixel(StartScreen), ToPixel(CurrentScreen));
		}
		else
		{
			ToggleActorUnderCursor();
		}
		Pinned->GetLevelViewportClient().Invalidate();
	}
	Cancel();
	return true;
}

void FMarqueeDeselectInputProcessor::ToggleActorUnderCursor() const
{
	TSharedPtr<SLevelViewport> Pinned = Viewport.Pin();
	TSharedPtr<FSceneViewport> SceneViewport = Pinned.IsValid() ? Pinned->GetSceneViewport() : nullptr;
	if (!SceneViewport.IsValid())
	{
		return;
	}
	const FIntPoint Pixel = ToPixel(StartScreen);
	HHitProxy* HitProxy = SceneViewport->GetHitProxy(Pixel.X, Pixel.Y);
	if (HitProxy && HitProxy->IsA(HActor::StaticGetType()))
	{
		if (AActor* Actor = static_cast<HActor*>(HitProxy)->Actor)
		{
			const FScopedTransaction Transaction(LOCTEXT("ClickingOnActors", "Clicking on Actors"));
			GEditor->SelectActor(Actor, !Actor->IsSelected(), /*bNotify*/ true);
		}
	}
}

void FMarqueeDeselectInputProcessor::ShowOverlay()
{
	TSharedPtr<SLevelViewport> Pinned = Viewport.Pin();
	if (!Pinned.IsValid() || Overlay.IsValid())
	{
		return;
	}
	Overlay = SNew(SCanvas)
		.Visibility(EVisibility::HitTestInvisible)
		+ SCanvas::Slot()
		.Position_Lambda([this]() { const FVector2D A = ToLocal(StartScreen), B = ToLocal(CurrentScreen); return FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)); })
		.Size_Lambda([this]() { const FVector2D A = ToLocal(StartScreen), B = ToLocal(CurrentScreen); return FVector2D(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y)); })
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("MarqueeSelection"))
			.BorderBackgroundColor(FLinearColor(1.0f, 0.35f, 0.25f, 1.0f))   // reddish: this marquee removes
		];
	Pinned->AddOverlayWidget(Overlay.ToSharedRef());
}

void FMarqueeDeselectInputProcessor::HideOverlay()
{
	if (Overlay.IsValid())
	{
		if (TSharedPtr<SLevelViewport> Pinned = Viewport.Pin())
		{
			Pinned->RemoveOverlayWidget(Overlay.ToSharedRef());
		}
		Overlay.Reset();
	}
}

void FMarqueeDeselectInputProcessor::Cancel()
{
	HideOverlay();
	bPressed = false;
	bDragging = false;
	Viewport.Reset();
}

#undef LOCTEXT_NAMESPACE
