#pragma once

#include "CoreMinimal.h"
#include "TerInstantReplayFfmpegDiscovery.h"
#include "TerInstantReplayPipeline.h"

class UTerInstantReplaySettings;
class FTerReplayCapture;

struct FTerInstantReplaySessionConfig
{
    bool bAutomaticallyRecordReplay = true;
    int32 BufferLengthSeconds = 30;
    FIntPoint OutputResolution = FIntPoint(1280, 720);
    int32 FramesPerSecond = 60;
    int32 BitrateMbps = 12;
    bool bUseHardwareEncoder = true;
    FString SaveDirectory;
    FString ConfiguredFfmpegPath;
    int32 ManualMaximumSeconds = 300;

    static FTerInstantReplaySessionConfig FromSettings(const UTerInstantReplaySettings& Settings);
};

enum class ETerInstantReplaySessionState : uint8
{
    WaitingForFfmpeg,
    Ready,
    FfmpegUnavailable,
    Stopped
};

// Game-thread owner; the module retains stopped sessions until worker/GT handoffs finish.
class FTerInstantReplaySession
{
public:
    FTerInstantReplaySession(FTerInstantReplaySessionConfig InConfig, uint64 InDiscoveryGeneration);
    ~FTerInstantReplaySession();

    void ApplyFfmpegResult(uint64 Generation, const FTerInstantReplayFfmpegResult& Result);
    void SetRecordingActive(bool bActive);
    void Stop();
    void SaveReplay();
    void ToggleManualRecording();
    void Screenshot();
    bool IsManualRecording() const;
    void Status() const;
    void CancelAndDrain();
    bool IsFinished() const;
    bool IsCaptureRegistered() const;
    bool IsFrameDelegateRegistered() const;
    TFunction<void(const FTerReplayResult&)> OnResult;

    bool CanStartAutomaticReplay() const;
    bool IsRecordingActive() const;
    bool IsThrottleDelegateRegistered() const;
    ETerInstantReplaySessionState GetState() const;
    uint64 GetDiscoveryGeneration() const;
    const FTerInstantReplaySessionConfig& GetConfig() const;

private:
    bool ShouldDisableCPUThrottling() const;
    void StartRecording();
    void OnFrame();
    void PumpResults();
    void StopRecordingCapture();
    void EnsureFrameHook();
    void RemoveUnusedFrameHook();
    FTerReplayMetadata CaptureMetadata() const;

    FTerInstantReplaySessionConfig Config;
    uint64 DiscoveryGeneration = 0;
    FGuid SessionId;
    ETerInstantReplaySessionState State = ETerInstantReplaySessionState::WaitingForFfmpeg;
    FTerInstantReplayFfmpegResult Ffmpeg;
    bool bRecordingActive = false;
    FDelegateHandle ThrottleDelegateHandle;
    FDelegateHandle FrameHandle;
    TSharedPtr<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline;
    TSharedPtr<FTerReplayCapture, ESPMode::ThreadSafe> Capture;
    FGraphEventRef CompletionTask;
    double PIEStartSeconds = 0;
    FString PIEStartedAtUTC;
    bool bFinished = true;
    bool bPIEEnded = false;
    bool bManualRequested = false;
    double ManualRequestedAt = 0;
    TSharedPtr<FTerReplayPipeline, ESPMode::ThreadSafe> ScreenshotWork;
    TSharedPtr<FTerReplayCapture, ESPMode::ThreadSafe> ScreenshotCapture;
    FGraphEventRef ScreenshotCompletion;
};
