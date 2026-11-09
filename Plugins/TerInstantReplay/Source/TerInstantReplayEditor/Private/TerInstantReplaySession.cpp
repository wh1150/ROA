#include "TerInstantReplaySession.h"

#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "TerInstantReplayLog.h"
#include "TerInstantReplaySettings.h"
#include "TerInstantReplayCapture.h"
#include "TerInstantReplayCommands.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Misc/CoreDelegates.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Slate/SceneViewport.h"
#include "Misc/Paths.h"

FTerInstantReplaySessionConfig FTerInstantReplaySessionConfig::FromSettings(const UTerInstantReplaySettings& Settings)
{
    check(IsInGameThread());

    FTerInstantReplaySessionConfig Config;
    Config.bAutomaticallyRecordReplay = Settings.bAutomaticallyRecordReplay;
    Config.BufferLengthSeconds = FMath::Max(1, Settings.BufferLengthSeconds);
    Config.OutputResolution = FIntPoint(FMath::Max(1280, Settings.OutputWidth), FMath::Max(720, Settings.OutputHeight));
    Config.OutputResolution.X += Config.OutputResolution.X % 2;
    Config.OutputResolution.Y += Config.OutputResolution.Y % 2;
    Config.FramesPerSecond = FMath::Max(60, Settings.FramesPerSecond);
    Config.BitrateMbps = FMath::Max(1, Settings.BitrateMbps);
    Config.bUseHardwareEncoder = Settings.bUseHardwareEncoder;
    Config.ManualMaximumSeconds = FMath::Clamp(Settings.ManualMaximumSeconds, 1, 3600);
    Config.ConfiguredFfmpegPath = Settings.FfmpegPath.FilePath;
    Config.SaveDirectory = Settings.SaveDirectory.Path.IsEmpty()
        ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TerInstantReplay"))
        : Settings.SaveDirectory.Path;
    Config.SaveDirectory = FPaths::ConvertRelativePathToFull(Config.SaveDirectory);
    return Config;
}

FTerInstantReplaySession::FTerInstantReplaySession(FTerInstantReplaySessionConfig InConfig, uint64 InDiscoveryGeneration)
    : Config(MoveTemp(InConfig))
    , DiscoveryGeneration(InDiscoveryGeneration)
    , SessionId(FGuid::NewGuid())
{
    check(IsInGameThread());
    PIEStartSeconds = FPlatformTime::Seconds();
    PIEStartedAtUTC = FDateTime::UtcNow().ToIso8601();
    UE_LOG(LogTerInstantReplay, Log, TEXT("PIE session %s created; automatic replay=%s."),
        *SessionId.ToString(), Config.bAutomaticallyRecordReplay ? TEXT("on") : TEXT("off"));
}

FTerInstantReplaySession::~FTerInstantReplaySession()
{
    Stop();
}

void FTerInstantReplaySession::ApplyFfmpegResult(uint64 Generation, const FTerInstantReplayFfmpegResult& Result)
{
    check(IsInGameThread());

    if (State == ETerInstantReplaySessionState::Stopped || Generation != DiscoveryGeneration)
    {
        return;
    }

    Ffmpeg = Result;
    State = Result.Status == ETerInstantReplayFfmpegStatus::Available
        ? ETerInstantReplaySessionState::Ready
        : ETerInstantReplaySessionState::FfmpegUnavailable;

    if (CanStartAutomaticReplay())
    {
        StartRecording();
    }
}

void FTerInstantReplaySession::SetRecordingActive(bool bActive)
{
    check(IsInGameThread());

    if (bActive && (State != ETerInstantReplaySessionState::Ready || !GEditor))
    {
        return;
    }

    bRecordingActive = bActive;

    if (bActive && !ThrottleDelegateHandle.IsValid())
    {
        UEditorEngine::FShouldDisableCPUThrottling Delegate =
            UEditorEngine::FShouldDisableCPUThrottling::CreateRaw(this, &FTerInstantReplaySession::ShouldDisableCPUThrottling);
        ThrottleDelegateHandle = Delegate.GetHandle();
        GEditor->ShouldDisableCPUThrottlingDelegates.Add(MoveTemp(Delegate));
    }
    else if (!bActive && ThrottleDelegateHandle.IsValid())
    {
        if (GEditor)
        {
            const FDelegateHandle Handle = ThrottleDelegateHandle;
            GEditor->ShouldDisableCPUThrottlingDelegates.RemoveAll([Handle](const UEditorEngine::FShouldDisableCPUThrottling& Delegate)
            {
                return Delegate.GetHandle() == Handle;
            });
        }

        ThrottleDelegateHandle.Reset();
    }
}

void FTerInstantReplaySession::Stop()
{
    check(IsInGameThread());

    if (State == ETerInstantReplaySessionState::Stopped)
    {
        return;
    }

    bPIEEnded = true;
    bManualRequested = false;
    if (GEngine)
    {
        GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
    }
    StopRecordingCapture();
    FCoreDelegates::OnEndFrame.Remove(FrameHandle);
    FrameHandle.Reset();
    if (ScreenshotCapture)
    {
        ScreenshotCapture->Detach();
        ScreenshotCapture.Reset();
    }
    if (ScreenshotWork)
    {
        ScreenshotWork->bStop.Store(true);
    }
    State = ETerInstantReplaySessionState::Stopped;
    UE_LOG(LogTerInstantReplay, Log, TEXT("PIE session %s stopped."), *SessionId.ToString());
}

bool FTerInstantReplaySession::CanStartAutomaticReplay() const
{
    return Config.bAutomaticallyRecordReplay && State == ETerInstantReplaySessionState::Ready;
}

bool FTerInstantReplaySession::IsRecordingActive() const
{
    return bRecordingActive;
}

bool FTerInstantReplaySession::IsThrottleDelegateRegistered() const
{
    if (!GEditor || !ThrottleDelegateHandle.IsValid())
    {
        return false;
    }

    return GEditor->ShouldDisableCPUThrottlingDelegates.ContainsByPredicate(
        [this](const UEditorEngine::FShouldDisableCPUThrottling& Delegate)
        {
            return Delegate.GetHandle() == ThrottleDelegateHandle;
        });
}

ETerInstantReplaySessionState FTerInstantReplaySession::GetState() const
{
    return State;
}

uint64 FTerInstantReplaySession::GetDiscoveryGeneration() const
{
    return DiscoveryGeneration;
}

const FTerInstantReplaySessionConfig& FTerInstantReplaySession::GetConfig() const
{
    return Config;
}

bool FTerInstantReplaySession::ShouldDisableCPUThrottling() const
{
    return bRecordingActive;
}

void FTerInstantReplaySession::StartRecording()
{
    check(IsInGameThread());
    if (Pipeline || State != ETerInstantReplaySessionState::Ready)
    {
        return;
    }
    bFinished = false;
    Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(Config, Ffmpeg.ExecutablePath, SessionId);
    Pipeline->Map = CaptureMetadata().Map;
    Pipeline->SessionStartedAt = PIEStartedAtUTC;
    Capture = MakeShared<FTerReplayCapture, ESPMode::ThreadSafe>(Pipeline.ToSharedRef());
    Capture->Attach();
    SetRecordingActive(true);
    EnsureFrameHook();
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Work = Pipeline.ToSharedRef();
    Work->WorkerTask = FFunctionGraphTask::CreateAndDispatchWhenReady([Work]()
    {
        Work->Run();
    }, TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);
    CompletionTask = FFunctionGraphTask::CreateAndDispatchWhenReady([this]()
    {
        StopRecordingCapture();
        PumpResults();
        if (Pipeline->bFailed.Load() && !bPIEEnded)
        {
            State = ETerInstantReplaySessionState::FfmpegUnavailable;
        }
        Pipeline.Reset();
        bManualRequested = false;
        if (GEngine)
        {
            GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
        }
        RemoveUnusedFrameHook();
        bFinished = true;
    }, TStatId(), Work->WorkerTask, ENamedThreads::GameThread);
}

void FTerInstantReplaySession::OnFrame()
{
    check(IsInGameThread());
    if (Capture)
    {
        Capture->UpdateViewport();
    }
    if (ScreenshotCapture)
    {
        ScreenshotCapture->UpdateViewport();
    }
    if (bManualRequested && FPlatformTime::Seconds() - ManualRequestedAt >= Config.ManualMaximumSeconds)
    {
        ToggleManualRecording();
    }
    if (bManualRequested && Pipeline && Pipeline->bManualFailed.Exchange(false))
    {
        ToggleManualRecording();
    }
    if (Pipeline && !Config.bAutomaticallyRecordReplay && !bManualRequested && !Pipeline->bManualActive.Load())
    {
        StopRecordingCapture();
    }
    PumpResults();
}

void FTerInstantReplaySession::PumpResults()
{
    if (!Pipeline)
    {
        return;
    }
    TArray<FTerReplayResult> Results;
    {
        FScopeLock Lock(&Pipeline->Mutex);
        Swap(Results, Pipeline->Results);
    }
    for (const FTerReplayResult& Result : Results)
    {
        if (OnResult)
        {
            OnResult(Result);
        }
    }
}

FTerReplayMetadata FTerInstantReplaySession::CaptureMetadata() const
{
    check(IsInGameThread());
    FTerReplayMetadata Data;
    Data.Map = TEXT("PIE");
    Data.ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    Data.SavedAt = FDateTime::UtcNow().ToIso8601();
    Data.PIESeconds = FPlatformTime::Seconds() - PIEStartSeconds;
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (GEditor)
    {
        const FViewport* Target = GEditor->GetPIEViewport();
        for (const FWorldContext& Context : GEditor->GetWorldContexts())
        {
            if (Context.WorldType == EWorldType::PIE && Context.GameViewport && Context.GameViewport->Viewport == Target)
            {
                World = Context.World();
                break;
            }
        }
    }
    if (World)
    {
        Data.Map = World->GetMapName();
        Data.Map.RemoveFromStart(World->StreamingLevelsPrefix);
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            APlayerController* Player = It->Get();
            if (Player && Player->IsLocalController())
            {
                if (Player->GetPawn())
                {
                    Data.bHasPawn = true;
                    Data.Location = Player->GetPawn()->GetActorLocation();
                    Data.Rotation = Player->GetPawn()->GetActorRotation();
                }
                break;
            }
        }
    }
    if (Pipeline)
    {
        const double Elapsed = FMath::Max(0.001, FPlatformTime::Seconds() - Pipeline->StartSeconds.Load());
        Data.CaptureFPS = Pipeline->Captured.Load() / Elapsed;
        Data.Repeats = Pipeline->Repeated.Load();
        Data.Drops = Pipeline->Dropped.Load();
        FScopeLock Lock(&Pipeline->Mutex);
        Data.Encoder = Pipeline->Encoder;
    }
    return Data;
}

void FTerInstantReplaySession::SaveReplay()
{
    check(IsInGameThread());
    if (!Config.bAutomaticallyRecordReplay || !Pipeline || !Pipeline->bStarted.Load() || State == ETerInstantReplaySessionState::Stopped)
    {
        if (OnResult)
        {
            OnResult(
            {
                Pipeline && (Pipeline->bStop.Load() || Pipeline->bFailed.Load())
                    ? TEXT("Replay recording has stopped. Start a new PIE session to record again.")
                    : TEXT("Replay buffer is not recording yet."), FString(), true
            });
        }
        return;
    }
    FTerReplaySaveRequest Request;
    Request.Cutoff = FPlatformTime::Seconds() - Pipeline->StartSeconds.Load();
    Request.Metadata = CaptureMetadata();
    Request.Output = FPaths::Combine(Config.SaveDirectory, TerInstantReplayPipelinePrivate::OutputName(
        Request.Metadata.Map, FDateTime::Now(), FGuid::NewGuid(), TEXT("mp4")));
    if (!Pipeline->QueueSave(MoveTemp(Request)) && OnResult)
    {
        OnResult(
        {
            Pipeline->bStop.Load() || Pipeline->bFailed.Load()
                ? TEXT("Replay recording has stopped. Start a new PIE session to record again.")
                : TEXT("Replay save queue is full (one active, one waiting)."), FString(), true
        });
    }
}

void FTerInstantReplaySession::Status() const
{
    if (Pipeline)
    {
        const double Elapsed = FMath::Max(0.001, FPlatformTime::Seconds() - Pipeline->StartSeconds.Load());
        FScopeLock Lock(&Pipeline->Mutex);
        UE_LOG(LogTerInstantReplay, Display, TEXT("Encoder=%s capture=%.2f fps repeats=%lld drops=%lld segments=%d bytes=%lld saves=%d capture hook=%d"),
            *Pipeline->Encoder, Pipeline->Captured.Load() / Elapsed, Pipeline->Repeated.Load(), Pipeline->Dropped.Load(),
            Pipeline->SegmentCount, Pipeline->BufferBytes, Pipeline->OutstandingSaves, IsCaptureRegistered());
    }
    else
    {
        UE_LOG(LogTerInstantReplay, Display, TEXT("Session idle: no capture callback, recording worker or buffer."));
    }
}

void FTerInstantReplaySession::CancelAndDrain()
{
    Stop();
    if (Pipeline)
    {
        Pipeline->bCancel.Store(true);
    }
    if (CompletionTask.IsValid())
    {
        FTaskGraphInterface::Get().WaitUntilTaskCompletes(CompletionTask, ENamedThreads::GameThread);
    }
    if (ScreenshotWork)
    {
        ScreenshotWork->bCancel.Store(true);
    }
    if (ScreenshotCompletion.IsValid())
    {
        FTaskGraphInterface::Get().WaitUntilTaskCompletes(ScreenshotCompletion, ENamedThreads::GameThread);
    }
}

bool FTerInstantReplaySession::IsFinished() const
{
    return bFinished && (!CompletionTask.IsValid() || CompletionTask->IsComplete())
        && (!ScreenshotCompletion.IsValid() || ScreenshotCompletion->IsComplete());
}

bool FTerInstantReplaySession::IsCaptureRegistered() const
{
    return (Capture && Capture->IsRegistered()) || (ScreenshotCapture && ScreenshotCapture->IsRegistered());
}

bool FTerInstantReplaySession::IsFrameDelegateRegistered() const
{
    return FrameHandle.IsValid() && FCoreDelegates::OnEndFrame.IsBoundToObject(this);
}

void FTerInstantReplaySession::EnsureFrameHook()
{
    if (!FrameHandle.IsValid())
    {
        FrameHandle = FCoreDelegates::OnEndFrame.AddRaw(this, &FTerInstantReplaySession::OnFrame);
    }
}

void FTerInstantReplaySession::RemoveUnusedFrameHook()
{
    if (!Capture && !ScreenshotCapture)
    {
        FCoreDelegates::OnEndFrame.Remove(FrameHandle);
        FrameHandle.Reset();
    }
}

void FTerInstantReplaySession::StopRecordingCapture()
{
    SetRecordingActive(false);
    if (Capture)
    {
        Capture->Detach();
        Capture.Reset();
    }
    if (Pipeline && !Pipeline->bStop.Load())
    {
        Pipeline->EndManual();
        Pipeline->bStop.Store(true);
    }
    RemoveUnusedFrameHook();
}

bool FTerInstantReplaySession::IsManualRecording() const
{
    return bManualRequested;
}

void FTerInstantReplaySession::ToggleManualRecording()
{
    check(IsInGameThread());
    if (bPIEEnded)
    {
        return;
    }
    if (bManualRequested)
    {
        bManualRequested = false;
        if (Pipeline)
        {
            Pipeline->EndManual();
        }
        if (GEngine)
        {
            GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
        }
        return;
    }
    if (State != ETerInstantReplaySessionState::Ready)
    {
        if (OnResult)
        {
            OnResult(
            {
                TEXT("FFmpeg is not ready. Install: winget install Gyan.FFmpeg; select ffmpeg.exe in Editor Preferences > General > Ter Instant Replay."), FString(), true
            });
        }
        return;
    }
    StartRecording();
    if (!Pipeline || Pipeline->bStop.Load() || Pipeline->bManualActive.Load())
    {
        if (OnResult)
        {
            OnResult(
            {
                TEXT("Previous recording is still finishing. Try again after it is saved."), FString(), true
            });
        }
        return;
    }
    bManualRequested = true;
    ManualRequestedAt = FPlatformTime::Seconds();
    FTerReplaySaveRequest Request;
    Request.Metadata = CaptureMetadata();
    Request.Output = FPaths::Combine(Config.SaveDirectory, TerInstantReplayPipelinePrivate::OutputName(
        Request.Metadata.Map + TEXT("_Manual"), FDateTime::Now(), FGuid::NewGuid(), TEXT("mp4")));
    Pipeline->BeginManual(MoveTemp(Request));
    if (GEngine)
    {
        const FText Shortcut = FTerInstantReplayCommands::Get().ToggleManualRecording->GetInputText();
        const FString StopInstruction = Shortcut.IsEmpty()
            ? TEXT("use the Manual Recording toolbar button or TerInstantReplay.Record to stop")
            : Shortcut.ToString() + TEXT(" to stop");
        GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), Config.ManualMaximumSeconds,
            FColor::Red, FString::Printf(TEXT("Ter Instant Replay: MANUAL RECORDING (%s)"), *StopInstruction));
    }
}

void FTerInstantReplaySession::Screenshot()
{
    check(IsInGameThread());
    if (bPIEEnded || ScreenshotWork)
    {
        return;
    }
    FViewport* Viewport = GEditor ? GEditor->GetPIEViewport() : nullptr;
    if (!Viewport || Viewport->GetSizeXY().X <= 0 || Viewport->GetSizeXY().Y <= 0)
    {
        if (OnResult)
        {
            OnResult(
            {
                TEXT("No local PIE viewport is available for a screenshot."), FString(), true
            });
        }
        return;
    }
    FTerInstantReplaySessionConfig ShotConfig = Config;
    ShotConfig.OutputResolution = Viewport->GetSizeXY();
    ScreenshotWork = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(ShotConfig, FString(), FGuid::NewGuid());
    ScreenshotWork->bAcceptFrames.Store(true);
    ScreenshotCapture = MakeShared<FTerReplayCapture, ESPMode::ThreadSafe>(ScreenshotWork.ToSharedRef());
    ScreenshotCapture->Attach();
    EnsureFrameHook();
    const FString Output = FPaths::Combine(Config.SaveDirectory, TerInstantReplayPipelinePrivate::OutputName(
        CaptureMetadata().Map, FDateTime::Now(), FGuid::NewGuid(), TEXT("png")));
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Work = ScreenshotWork.ToSharedRef();
    Work->WorkerTask = FFunctionGraphTask::CreateAndDispatchWhenReady([Work, Output]()
    {
        const double Deadline = FPlatformTime::Seconds() + 10;
        while (Work->Captured.Load() == 0 && !Work->bStop.Load() && !Work->bCancel.Load() && FPlatformTime::Seconds() < Deadline)
        {
            FPlatformProcess::SleepNoStats(0.005f);
        }
        TArray<FColor> Pixels;
        {
            FScopeLock Lock(&Work->Mutex);
            if (Work->Latest != INDEX_NONE && Work->FrameState[Work->Latest] == 2)
            {
                const int32 Slot = Work->Latest;
                Work->FrameState[Slot] = 3;
                const int32 Count = Work->Resolution.X * Work->Resolution.Y;
                Pixels.SetNumUninitialized(Count);
                FMemory::Memcpy(Pixels.GetData(), Work->Frames[Slot].GetData(), Count * sizeof(FColor));
            }
        }
        Work->bStop.Store(true);
        bool bOK = !Pixels.IsEmpty() && !Work->bCancel.Load();
        if (bOK)
        {
            for (FColor& Pixel : Pixels)
            {
                Pixel.A = 255;
            }
            TArray64<uint8> PNG;
            FImageUtils::PNGCompressImageArray(Work->Resolution.X, Work->Resolution.Y, Pixels, PNG);
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
            bOK = !PNG.IsEmpty() && FFileHelper::SaveArrayToFile(PNG, *Output);
        }
        Work->Report({bOK ? TEXT("Screenshot saved") : TEXT("Screenshot failed or was cancelled (no presented PIE frame)."),
            bOK ? Output : FString(), !bOK});
    }, TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);
    ScreenshotCompletion = FFunctionGraphTask::CreateAndDispatchWhenReady([this, Work]()
    {
        if (ScreenshotCapture)
        {
            ScreenshotCapture->Detach();
            ScreenshotCapture.Reset();
        }
        for (const FTerReplayResult& Result : Work->Results)
        {
            if (OnResult)
            {
                OnResult(Result);
            }
        }
        ScreenshotWork.Reset();
        RemoveUnusedFrameHook();
    }, TStatId(), Work->WorkerTask, ENamedThreads::GameThread);
}
