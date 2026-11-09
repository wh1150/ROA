#include "TerInstantReplayCapture.h"

#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "Rendering/SlateRenderer.h"
#include "ScreenPass.h"
#include "Slate/SceneViewport.h"
#include "Slate/SlateViewportProvider.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

FTerReplayCapture::FTerReplayCapture(TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> InPipeline)
    : Pipeline(MoveTemp(InPipeline))
{
}

void FTerReplayCapture::Attach()
{
    check(IsInGameThread());
    UpdateViewport();
    Handle = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddSP(
        AsShared(), &FTerReplayCapture::Present);
}

void FTerReplayCapture::UpdateViewport()
{
    check(IsInGameThread());
    const FSceneViewport* Viewport = GEditor ? static_cast<FSceneViewport*>(GEditor->GetPIEViewport()) : nullptr;
    TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetViewportWidget().Pin() : nullptr;
    TSharedPtr<SWindow> Window = Widget.IsValid() ? FSlateApplication::Get().FindWidgetWindow(Widget.ToSharedRef()) : nullptr;
    const FIntPoint ViewportSize = Viewport ? Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    const FVector2D WindowPosition = Window.IsValid() ? FVector2D(Window->GetPositionInScreen()) : FVector2D::ZeroVector;
    const FVector2D WindowSize = Window.IsValid() ? FVector2D(Window->GetSizeInScreen()) : FVector2D::ZeroVector;
    ++FramesSinceGeometryUpdate;
    if (FramesSinceGeometryUpdate < 30
        && CachedWidget.Pin() == Widget
        && CachedWindow.Pin() == Window
        && CachedViewportSize == ViewportSize
        && CachedWindowPosition == WindowPosition
        && CachedWindowSize == WindowSize)
    {
        return;
    }

    CachedWidget = Widget;
    CachedWindow = Window;
    CachedViewportSize = ViewportSize;
    CachedWindowPosition = WindowPosition;
    CachedWindowSize = WindowSize;
    FramesSinceGeometryUpdate = 0;

    FIntRect Rect;
    if (Window.IsValid())
    {
        FArrangedChildren Children(EVisibility::Visible);
        Children.AddWidget(FArrangedWidget(Window.ToSharedRef(), Window->GetWindowGeometryInWindow()));
        FWidgetPath Path(Window.ToSharedRef(), Children);
        if (Path.ExtendPathTo(FWidgetMatcher(Widget.ToSharedRef()), EVisibility::Visible))
        {
            const FArrangedWidget Arranged = Path.FindArrangedWidget(Widget.ToSharedRef()).Get(FArrangedWidget::GetNullWidget());
            const FVector2D Position = Arranged.Geometry.GetAbsolutePosition();
            const FVector2D Size = Arranged.Geometry.GetAbsoluteSize();
            Rect = FIntRect(FMath::RoundToInt(Position.X), FMath::RoundToInt(Position.Y),
                FMath::RoundToInt(Position.X + Size.X), FMath::RoundToInt(Position.Y + Size.Y));
        }
    }
    FScopeLock Lock(&GeometryMutex);
    WindowIdentity = Window.Get();
    CaptureRect = Rect;
}

void FTerReplayCapture::Detach()
{
    check(IsInGameThread());
    bDetached.Store(true);
    if (Handle.IsValid() && FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(Handle);
    }
    Handle.Reset();
    const TSharedRef<FTerReplayCapture, ESPMode::ThreadSafe> Self = AsShared();
    ENQUEUE_RENDER_COMMAND(TerReplayRelease)([Self](FRHICommandListImmediate& RHICmdList)
    {
        for (TUniquePtr<FRHIGPUTextureReadback>& Readback : Self->Readbacks)
        {
            Readback.Reset();
        }
    });
}

bool FTerReplayCapture::IsRegistered() const
{
    return Handle.IsValid();
}

void FTerReplayCapture::Present(SWindow& Window, ISlateViewportProvider& Provider)
{
    check(IsInRenderingThread());
    if (bDetached.Load() || Pipeline->bStop.Load() || !Pipeline->bAcceptFrames.Load())
    {
        return;
    }
    FIntRect Rect;
    {
        FScopeLock Lock(&GeometryMutex);
        if (WindowIdentity != &Window)
        {
            return;
        }
        Rect = CaptureRect;
    }
    FRHITexture* BackBuffer = Provider.GetBackBufferResource();
    if (!BackBuffer)
    {
        return;
    }
    Rect.Clip(FIntRect(FIntPoint::ZeroValue, BackBuffer->GetDesc().Extent));
    if (Rect.IsEmpty())
    {
        return;
    }

    // Read only signalled GPU copies. Never wait on a GPU fence in the render callback.
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (Pending[Index] && Readbacks[Index]->IsReady())
        {
            int32 Pitch = 0;
            const uint8* Pixels = static_cast<const uint8*>(Readbacks[Index]->Lock(Pitch));
            if (Pixels && Sequence[Index] > LastPublished)
            {
                Pipeline->Publish(Pixels, Pitch);
                LastPublished = Sequence[Index];
            }
            Readbacks[Index]->Unlock();
            Pending[Index] = false;
        }
    }
    const double Now = FPlatformTime::Seconds();
    if (Now < NextCapture)
    {
        Pipeline->Dropped.AddExchange(1);
        return;
    }
    int32 Free = INDEX_NONE;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (!Pending[Index])
        {
            Free = Index;
            break;
        }
    }
    if (Free == INDEX_NONE)
    {
        Pipeline->Dropped.AddExchange(1);
        return;
    }
    NextCapture = FMath::Max(NextCapture + 1.0 / Pipeline->FPS, Now - 0.5 / Pipeline->FPS);
    if (!Readbacks[Free])
    {
        Readbacks[Free] = MakeUnique<FRHIGPUTextureReadback>(TEXT("TerReplayReadback"));
    }
    const FIntPoint OutputSize = Pipeline->Resolution;
    const double Scale = FMath::Min(static_cast<double>(OutputSize.X) / Rect.Width(), static_cast<double>(OutputSize.Y) / Rect.Height());
    const FIntPoint ContentSize(FMath::Max(1, FMath::RoundToInt(Rect.Width() * Scale)), FMath::Max(1, FMath::RoundToInt(Rect.Height() * Scale)));
    const FIntPoint Offset = (OutputSize - ContentSize) / 2;
    FRDGBuilder Graph(FRHICommandListImmediate::Get());
    FRDGTextureRef Input = Graph.RegisterExternalTexture(CreateRenderTarget(BackBuffer, TEXT("TerReplayInput")));
    FRDGTextureRef Output = Graph.CreateTexture(FRDGTextureDesc::Create2D(OutputSize, PF_B8G8R8A8,
        FClearValueBinding::Black, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("TerReplayOutput"));
    AddClearRenderTargetPass(Graph, Output, FLinearColor::Black);
    AddDrawTexturePass(Graph, FScreenPassViewInfo(), Input, Output, Rect.Min, Rect.Size(),
        Offset, ContentSize, TStaticSamplerState<SF_Bilinear>::GetRHI());
    AddEnqueueCopyPass(Graph, Readbacks[Free].Get(), Output);
    Graph.Execute();
    Pending[Free] = true;
    Sequence[Free] = ++NextSequence;
}
