#pragma once

#include "CoreMinimal.h"
#include "RHI.h"
#include "RHIGPUReadback.h"
#include "TerInstantReplayPipeline.h"

class SWindow;
class SViewport;
class ISlateViewportProvider;

// Session-owned capture, detached by GT; a queued render release keeps readbacks alive through prior callbacks.
class FTerReplayCapture : public TSharedFromThis<FTerReplayCapture, ESPMode::ThreadSafe>
{
public:
    explicit FTerReplayCapture(TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> InPipeline);
    void Attach();
    void UpdateViewport();
    void Detach();
    bool IsRegistered() const;

private:
    void Present(SWindow& Window, ISlateViewportProvider& Provider);
    TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline;
    FCriticalSection GeometryMutex;
    const void* WindowIdentity = nullptr;
    FIntRect CaptureRect;
    FDelegateHandle Handle;
    // Game-thread-only geometry inputs; unchanged layouts are rechecked every 30 frames.
    TWeakPtr<SViewport> CachedWidget;
    TWeakPtr<SWindow> CachedWindow;
    FIntPoint CachedViewportSize = FIntPoint::ZeroValue;
    FVector2D CachedWindowPosition = FVector2D::ZeroVector;
    FVector2D CachedWindowSize = FVector2D::ZeroVector;
    int32 FramesSinceGeometryUpdate = 30;
    TAtomic<bool> bDetached
    {
        false
    };
    // Render-thread-only state.
    TUniquePtr<FRHIGPUTextureReadback> Readbacks[3];
    bool Pending[3] =
    {
        false, false, false
    };
    uint64 Sequence[3] =
    {
        0, 0, 0
    };
    uint64 NextSequence = 0;
    uint64 LastPublished = 0;
    double NextCapture = 0;
};
