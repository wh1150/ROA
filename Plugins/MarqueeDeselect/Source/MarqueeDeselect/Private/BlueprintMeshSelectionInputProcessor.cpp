#include "BlueprintMeshSelectionInputProcessor.h"

#include "BlueprintEditor.h"
#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "EditorViewportSelectabilityBridge.h"
#include "Engine/Blueprint.h"
#include "Framework/Application/SlateApplication.h"
#include "HitProxies.h"
#include "MarqueeDeselectSettings.h"
#include "SEditorViewport.h"
#include "SSubobjectEditor.h"
#include "Slate/SceneViewport.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Toolkits/ToolkitManager.h"
#include "UnrealWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SCanvas.h"

bool FBlueprintMeshSelectionInputProcessor::FindViewport(FSlateApplication& SlateApp, const FVector2D& Position)
{
	const FWidgetPath Path = SlateApp.LocateWindowUnderMouse(Position, SlateApp.GetInteractiveTopLevelWindows());
	TSharedPtr<SWidget> HitViewport;
	for (int32 Index = Path.Widgets.Num() - 1; Index >= 0; --Index)
	{
		if (Path.Widgets[Index].Widget->GetType() == FName(TEXT("SSCSEditorViewport")))
		{
			HitViewport = Path.Widgets[Index].Widget;
			break;
		}
	}
	if (!HitViewport.IsValid())
	{
		return false;
	}

	UAssetEditorSubsystem* Subsystem = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	for (UObject* Asset : Subsystem->GetAllEditedAssets())
	{
		if (!Cast<UBlueprint>(Asset))
		{
			continue;
		}
		TSharedPtr<IToolkit> Toolkit = FToolkitManager::Get().FindEditorForAsset(Asset);
		if (!Toolkit.IsValid() || Toolkit->GetToolkitFName() != FName(TEXT("BlueprintEditor")))
		{
			continue;
		}
		TSharedPtr<FBlueprintEditor> Editor = StaticCastSharedPtr<FBlueprintEditor>(Toolkit);
		// Compare addresses without depending on Kismet's private SSCSEditorViewport header.
		if (static_cast<const void*>(Editor->GetSubobjectViewport().Get()) != static_cast<const void*>(HitViewport.Get()))
		{
			continue;
		}
		TSharedPtr<SEditorViewport> Candidate = StaticCastSharedPtr<SEditorViewport>(HitViewport);
		TSharedPtr<FSceneViewport> Scene = Candidate->GetSceneViewport();
		AActor* Actor = Editor->GetPreviewActor();
		if (Actor && Scene.IsValid() && Scene->GetCachedGeometry().IsUnderLocation(Position)
			&& Editor->GetSubobjectEditor().IsValid())
		{
			BlueprintEditor = Editor;
			Viewport = Candidate;
			PreviewActor = Actor;
			return true;
		}
	}
	return false;
}

FVector2D FBlueprintMeshSelectionInputProcessor::ToLocal(const FVector2D& Position) const
{
	TSharedPtr<SEditorViewport> Widget = Viewport.Pin();
	TSharedPtr<FSceneViewport> Scene = Widget.IsValid() ? Widget->GetSceneViewport() : nullptr;
	return Scene.IsValid() ? FVector2D(Scene->GetCachedGeometry().AbsoluteToLocal(Position)) : FVector2D::ZeroVector;
}

FIntPoint FBlueprintMeshSelectionInputProcessor::ToPixel(const FVector2D& Position) const
{
	TSharedPtr<SEditorViewport> Widget = Viewport.Pin();
	TSharedPtr<FSceneViewport> Scene = Widget.IsValid() ? Widget->GetSceneViewport() : nullptr;
	if (!Scene.IsValid())
	{
		return FIntPoint::ZeroValue;
	}
	const FVector2D Size = Scene->GetCachedGeometry().GetLocalSize();
	const FIntPoint Pixels = Scene->GetSizeXY();
	const FVector2D Local = ToLocal(Position);
	return FIntPoint(FMath::FloorToInt(Local.X * Pixels.X / FMath::Max(1.0, Size.X)),
		FMath::FloorToInt(Local.Y * Pixels.Y / FMath::Max(1.0, Size.Y)));
}

bool FBlueprintMeshSelectionInputProcessor::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event)
{
	const FModifierKeysState Mods = Event.GetModifierKeys();
	const bool bShiftClick = Mods.IsShiftDown() && !Mods.IsControlDown() && !Mods.IsAltDown();
	const bool bCtrlDrag = Mods.IsControlDown() && (!Mods.IsShiftDown() || Mods.IsAltDown());
	if (!GetDefault<UMarqueeDeselectSettings>()->bEnabled || Event.GetEffectingButton() != EKeys::LeftMouseButton
		|| (!bShiftClick && !bCtrlDrag) || !GEditor || GEditor->PlayWorld || SlateApp.AnyMenusVisible())
	{
		return false;
	}
	Cancel();
	if (!FindViewport(SlateApp, Event.GetScreenSpacePosition()))
	{
		return false;
	}
	TSharedPtr<FSceneViewport> Scene = Viewport.Pin()->GetSceneViewport();
	const FIntPoint Pixel = ToPixel(Event.GetScreenSpacePosition());
	HHitProxy* Proxy = Scene->GetHitProxy(Pixel.X, Pixel.Y);
	if (Proxy && Proxy->IsA(HWidgetAxis::StaticGetType()))
	{
		Cancel();
		return false;
	}

	bPressed = true;
	bClickOnly = bShiftClick;
	bToggleClick = Mods.IsControlDown() && !Mods.IsAltDown();
	Mode = bShiftClick || (Mods.IsAltDown() && Mods.IsShiftDown()) ? ESelectionMode::Add
		: Mods.IsAltDown() ? ESelectionMode::Replace : ESelectionMode::Remove;
	StartScreen = CurrentScreen = Event.GetScreenSpacePosition();
	return true;
}

bool FBlueprintMeshSelectionInputProcessor::HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& Event)
{
	if (!bPressed)
	{
		return false;
	}
	CurrentScreen = Event.GetScreenSpacePosition();
	if (!bDragging && FVector2D::Distance(StartScreen, CurrentScreen) > GetDefault<UMarqueeDeselectSettings>()->DragThreshold)
	{
		bDragging = true;
		if (!bClickOnly)
		{
			ShowOverlay();
		}
	}
	return true;
}

bool FBlueprintMeshSelectionInputProcessor::HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& Event)
{
	if (!bPressed || Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return false;
	}
	CurrentScreen = Event.GetScreenSpacePosition();
	if (!bClickOnly || !bDragging)
	{
		ApplySelection(bDragging);
	}
	Cancel();
	return true;
}

void FBlueprintMeshSelectionInputProcessor::ApplySelection(bool bRectangle)
{
	TSharedPtr<FBlueprintEditor> Editor = BlueprintEditor.Pin();
	TSharedPtr<SEditorViewport> Widget = Viewport.Pin();
	if (!Editor.IsValid() || !Widget.IsValid() || !PreviewActor.IsValid()
		|| Editor->GetPreviewActor() != PreviewActor.Get())
	{
		return;
	}
	TSharedPtr<FSceneViewport> Scene = Widget->GetSceneViewport();
	TSharedPtr<SSubobjectEditor> Tree = Editor->GetSubobjectEditor();
	if (!Scene.IsValid() || !Tree.IsValid())
	{
		return;
	}

	const FIntPoint Size = Scene->GetSizeXY();
	const FIntPoint A = ToPixel(StartScreen);
	const FIntPoint B = bRectangle ? ToPixel(CurrentScreen) : A;
	const FIntRect Rect(FMath::Clamp(FMath::Min(A.X, B.X), 0, Size.X),
		FMath::Clamp(FMath::Min(A.Y, B.Y), 0, Size.Y),
		FMath::Clamp(FMath::Max(A.X, B.X) + 1, 0, Size.X),
		FMath::Clamp(FMath::Max(A.Y, B.Y) + 1, 0, Size.Y));
	if (Rect.IsEmpty())
	{
		return;
	}

	// Hide transform widgets only while rendering the pick buffer, so they cannot cover mesh pixels.
	TSharedPtr<FEditorViewportClient> Client = Widget->GetViewportClient();
	const bool bWidgets = Client->EngineShowFlags.ModeWidgets;
	Client->EngineShowFlags.SetModeWidgets(false);
	Scene->InvalidateHitProxy();
	const TArray<FColor>& Pixels = Scene->GetRawHitProxyData(Rect);
	TSet<uint32> Seen;
	TArray<FSubobjectEditorTreeNodePtrType> Hits;
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const int32 Index = Y * Size.X + X;
			if (!Pixels.IsValidIndex(Index))
			{
				continue;
			}
			const FColor Color = Pixels[Index];
			const uint32 Key = Color.ToPackedARGB();
			if (Seen.Contains(Key))
			{
				continue;
			}
			Seen.Add(Key);
			HHitProxy* Proxy = GetHitProxyById(FHitProxyId(Color));
			if (!Proxy || !Proxy->IsA(HActor::StaticGetType()))
			{
				continue;
			}
			const HActor* ActorProxy = static_cast<HActor*>(Proxy);
			const UPrimitiveComponent* Component = Cast<UStaticMeshComponent>(ActorProxy->PrimComponent);
			if (!Component)
			{
				// Component icons (e.g. the Ter Decal icon) are visualization billboards; the tree selects the component they show.
				const UBillboardComponent* Icon = Cast<UBillboardComponent>(ActorProxy->PrimComponent);
				Component = Icon && Icon->IsVisualizationComponent() ? Icon : nullptr;
			}
			// Editor-only icons report IsVisible() false even while drawn; being in the hit proxy buffer is proof enough.
			if (ActorProxy->Actor == PreviewActor.Get() && Component && (Component->IsVisible() || Component->IsVisualizationComponent())
				&& (!Editor->GetViewportSelectabilityBridge() || Editor->GetViewportSelectabilityBridge()->IsObjectSelectableInViewport(const_cast<UPrimitiveComponent*>(Component))))
			{
				// Including attachments maps an icon to the component it is attached to.
				FSubobjectEditorTreeNodePtrType Node = Tree->FindSlateNodeForObject(Component, Component->IsVisualizationComponent());
				if (Node.IsValid())
				{
					Hits.AddUnique(Node);
				}
			}
		}
	}
	Client->EngineShowFlags.SetModeWidgets(bWidgets);
	Scene->InvalidateHitProxy();

	TArray<FSubobjectEditorTreeNodePtrType> Desired = Mode == ESelectionMode::Replace
		? TArray<FSubobjectEditorTreeNodePtrType>() : Tree->GetSelectedNodes();
	for (const FSubobjectEditorTreeNodePtrType& Hit : Hits)
	{
		if (bToggleClick && !bRectangle)
		{
			if (Desired.Contains(Hit)) { Desired.Remove(Hit); }
			else { Desired.Add(Hit); }
		}
		else if (Mode == ESelectionMode::Remove)
		{
			Desired.Remove(Hit);
		}
		else
		{
			Desired.AddUnique(Hit);
		}
	}
	Tree->ClearSelection();
	Tree->GetDragDropTree()->SetItemSelection(Desired, true, ESelectInfo::Direct);
	Client->Invalidate();
}

void FBlueprintMeshSelectionInputProcessor::ShowOverlay()
{
	TSharedPtr<SEditorViewport> Widget = Viewport.Pin();
	if (!Widget.IsValid())
	{
		return;
	}
	const FLinearColor Color = Mode == ESelectionMode::Remove ? FLinearColor(1.f, .25f, .2f)
		: Mode == ESelectionMode::Add ? FLinearColor(.2f, 1.f, .4f) : FLinearColor(.2f, .6f, 1.f);
	Overlay = SNew(SCanvas).Visibility(EVisibility::HitTestInvisible)
		+ SCanvas::Slot()
		.Position_Lambda([this]() { const FVector2D A = ToLocal(StartScreen), B = ToLocal(CurrentScreen); return FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)); })
		.Size_Lambda([this]() { const FVector2D A = ToLocal(StartScreen), B = ToLocal(CurrentScreen); return FVector2D(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y)); })
		[
			SNew(SBorder).BorderImage(FAppStyle::GetBrush("MarqueeSelection")).BorderBackgroundColor(Color)
		];
	Widget->AddOverlayWidget(Overlay.ToSharedRef());
}

void FBlueprintMeshSelectionInputProcessor::Tick(float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor)
{
	TSharedPtr<FBlueprintEditor> Editor = BlueprintEditor.Pin();
	if (bPressed && (!SlateApp.IsActive() || !Viewport.IsValid() || !Editor.IsValid()
		|| Editor->GetPreviewActor() != PreviewActor.Get()))
	{
		Cancel();
	}
}

bool FBlueprintMeshSelectionInputProcessor::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event)
{
	if (bPressed && Event.GetKey() == EKeys::Escape)
	{
		Cancel();
		return true;
	}
	return false;
}

void FBlueprintMeshSelectionInputProcessor::Cancel()
{
	if (Overlay.IsValid())
	{
		if (TSharedPtr<SEditorViewport> Widget = Viewport.Pin())
		{
			Widget->RemoveOverlayWidget(Overlay.ToSharedRef());
		}
		Overlay.Reset();
	}
	bPressed = false;
	bDragging = false;
	Viewport.Reset();
	BlueprintEditor.Reset();
	PreviewActor.Reset();
}
