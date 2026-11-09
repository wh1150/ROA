#include "TerInstantReplayEditorModule.h"

#include "Editor.h"
#include "Framework/Commands/UICommandList.h"
#include "HAL/IConsoleManager.h"
#include "TerInstantReplayCommands.h"
#include "TerInstantReplayLog.h"
#include "TerInstantReplaySettings.h"
#include "Kismet2/DebuggerCommands.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "TerInstantReplayStyle.h"
#include "ToolMenus.h"
#include "UObject/UnrealType.h"
#include "RenderingThread.h"
#include "IImageWrapperModule.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "TerInstantReplayEditor"

DEFINE_LOG_CATEGORY(LogTerInstantReplay);

FTerInstantReplayEditorModule::~FTerInstantReplayEditorModule() = default;

void FTerInstantReplayEditorModule::StartupModule()
{
    check(IsInGameThread());

    FTerInstantReplayStyle::Register();
    FTerInstantReplayCommands::Register();
    FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    Notifications.OnConvert = [this](const FString& Format, const FString& File)
    {
        ConvertFile(Format, File);
    };
    bCommandsRegistered = true;

    if (ensure(FPlayWorldCommands::GlobalPlayWorldActions.IsValid()))
    {
        FPlayWorldCommands::GlobalPlayWorldActions->MapAction(
            FTerInstantReplayCommands::Get().SaveReplay,
            FExecuteAction::CreateRaw(this, &FTerInstantReplayEditorModule::SaveReplay));
        FPlayWorldCommands::GlobalPlayWorldActions->MapAction(
            FTerInstantReplayCommands::Get().ToggleManualRecording,
            FExecuteAction::CreateRaw(this, &FTerInstantReplayEditorModule::ToggleManualRecording),
            FCanExecuteAction(), FIsActionChecked::CreateLambda([this]()
            {
                return ActiveSession && ActiveSession->IsManualRecording();
            }));
        FPlayWorldCommands::GlobalPlayWorldActions->MapAction(
            FTerInstantReplayCommands::Get().Screenshot,
            FExecuteAction::CreateRaw(this, &FTerInstantReplayEditorModule::Screenshot));
    }

    SaveConsoleCommand = MakeUnique<FAutoConsoleCommand>(
        TEXT("TerInstantReplay.Save"),
        TEXT("Save the recent PIE replay."),
        FConsoleCommandDelegate::CreateRaw(this, &FTerInstantReplayEditorModule::SaveReplay));
    StatusConsoleCommand = MakeUnique<FAutoConsoleCommand>(
        TEXT("TerInstantReplay.Status"), TEXT("Show recorder statistics and registration state."),
        FConsoleCommandDelegate::CreateLambda([this]()
        {
            if (ActiveSession)
            {
                ActiveSession->Status();
            }
        }));
    ManualConsoleCommand = MakeUnique<FAutoConsoleCommand>(TEXT("TerInstantReplay.Record"),
        TEXT("Toggle manual PIE recording."), FConsoleCommandDelegate::CreateRaw(this, &FTerInstantReplayEditorModule::ToggleManualRecording));
    ScreenshotConsoleCommand = MakeUnique<FAutoConsoleCommand>(TEXT("TerInstantReplay.Screenshot"),
        TEXT("Save a native-resolution PNG of the local PIE viewport."), FConsoleCommandDelegate::CreateRaw(this, &FTerInstantReplayEditorModule::Screenshot));
    ConvertConsoleCommand = MakeUnique<FAutoConsoleCommand>(TEXT("TerInstantReplay.Convert"),
        TEXT("Convert <gif|webm> [mp4 file]. Defaults to the last saved clip."),
        FConsoleCommandWithArgsDelegate::CreateRaw(this, &FTerInstantReplayEditorModule::Convert));

    MenuStartupHandle = UToolMenus::RegisterStartupCallback(
        FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FTerInstantReplayEditorModule::RegisterMenus));
    PostPIEStartedHandle = FEditorDelegates::PostPIEStarted.AddRaw(this, &FTerInstantReplayEditorModule::OnPostPIEStarted);
    PrePIEEndedHandle = FEditorDelegates::PrePIEEnded.AddRaw(this, &FTerInstantReplayEditorModule::OnPIEEnded);
    EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FTerInstantReplayEditorModule::OnPIEEnded);
    EnginePreExitHandle = FCoreDelegates::OnEnginePreExit.AddRaw(this, &FTerInstantReplayEditorModule::BeginShutdown);

    UTerInstantReplaySettings* MutableSettings = GetMutableDefault<UTerInstantReplaySettings>();
    Settings = MutableSettings;
    SettingsChangedHandle = MutableSettings->OnSettingChanged().AddRaw(this, &FTerInstantReplayEditorModule::OnSettingsChanged);
    StartDiscovery(MutableSettings->FfmpegPath.FilePath);

    UE_LOG(LogTerInstantReplay, Log, TEXT("Module loaded. SaveReplay mapped=%s; default chord Ctrl+Alt+F8; settings are per-project user preferences."),
        GetRegistrationState().bSaveCommandMapped ? TEXT("yes") : TEXT("no"));
}

void FTerInstantReplayEditorModule::ShutdownModule()
{
    BeginShutdown();
}

bool FTerInstantReplayEditorModule::SupportsDynamicReloading()
{
    // Process/task callbacks must be drained before this module's code can disappear.
    return false;
}

void FTerInstantReplayEditorModule::RegisterMenus()
{
    check(IsInGameThread());

    if (bShuttingDown)
    {
        return;
    }

    FToolMenuOwnerScoped Owner(this);
    UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.LevelEditorToolBar.PlayToolBar"));
    FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Play"));
    FToolMenuEntry Entry = FToolMenuEntry::InitToolBarButton(
        FTerInstantReplayCommands::Get().SaveReplay,
        TAttribute<FText>(),
        TAttribute<FText>(),
        FTerInstantReplayCommands::Get().SaveReplay->GetIcon(),
        NAME_None,
        FName(TEXT("TerInstantReplay.SaveReplay")));
    Entry.SetCommandList(FPlayWorldCommands::GlobalPlayWorldActions);
    Section.AddEntry(Entry);
    FToolMenuEntry ManualEntry = FToolMenuEntry::InitToolBarButton(FTerInstantReplayCommands::Get().ToggleManualRecording);
    ManualEntry.SetCommandList(FPlayWorldCommands::GlobalPlayWorldActions);
    Section.AddEntry(ManualEntry);
    FToolMenuEntry ScreenshotEntry = FToolMenuEntry::InitToolBarButton(FTerInstantReplayCommands::Get().Screenshot);
    ScreenshotEntry.SetCommandList(FPlayWorldCommands::GlobalPlayWorldActions);
    Section.AddEntry(ScreenshotEntry);
}

void FTerInstantReplayEditorModule::ToggleManualRecording()
{
    if (!bShuttingDown && ActiveSession)
    {
        ActiveSession->ToggleManualRecording();
    }
    else if (!bShuttingDown)
    {
        Notifications.Show(LOCTEXT("ManualNoPIE", "Start PIE before recording."), true);
    }
}

void FTerInstantReplayEditorModule::Screenshot()
{
    if (!bShuttingDown && ActiveSession)
    {
        ActiveSession->Screenshot();
    }
    else if (!bShuttingDown)
    {
        Notifications.Show(LOCTEXT("ScreenshotNoPIE", "Start PIE before taking a screenshot."), true);
    }
}

void FTerInstantReplayEditorModule::Convert(const TArray<FString>& Arguments)
{
    if (Arguments.Num() < 1 || Arguments.Num() > 2)
    {
        Notifications.Show(LOCTEXT("ConvertUsage", "Usage: TerInstantReplay.Convert <gif|webm> [mp4 file]"), true);
        return;
    }
    ConvertFile(Arguments[0].ToLower(), Arguments.Num() == 2 ? Arguments[1] : LastClip);
}

void FTerInstantReplayEditorModule::ConvertFile(const FString& Format, const FString& File)
{
    check(IsInGameThread());
    if (bShuttingDown)
    {
        return;
    }
    if ((Format != TEXT("gif") && Format != TEXT("webm")) || !File.EndsWith(TEXT(".mp4")))
    {
        Notifications.Show(LOCTEXT("ConvertInput", "Choose GIF or WebM and an MP4 clip, or save a clip first."), true);
        return;
    }
    if (CachedFfmpegResult.Status != ETerInstantReplayFfmpegStatus::Available)
    {
        ShowFfmpegFailure(CachedFfmpegResult);
        return;
    }
    TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe> Job = MakeShared<FTerReplayConversionJob, ESPMode::ThreadSafe>();
    Job->Executable = CachedFfmpegResult.ExecutablePath;
    Job->Format = Format;
    Job->Input = FPaths::ConvertRelativePathToFull(File);
    Job->Output = FPaths::GetPath(Job->Input) / (FPaths::GetBaseFilename(Job->Input) + TEXT("_")
        + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".") + Format);
    ConversionJobs.Add(Job);
    Job->WorkerTask = FFunctionGraphTask::CreateAndDispatchWhenReady([Job]()
    {
        Job->Run();
    }, TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);
    Job->CompletionTask = FFunctionGraphTask::CreateAndDispatchWhenReady([this, Job]()
    {
        if (!bShuttingDown)
        {
            Notifications.Show(FText::FromString(Job->Result.Message), Job->Result.bFailure, Job->Result.Output);
        }
        ConversionJobs.RemoveSingle(Job);
    }, TStatId(), Job->WorkerTask, ENamedThreads::GameThread);
    Notifications.Show(LOCTEXT("ConvertStarted", "Converting clip in the background…"));
}

void FTerInstantReplayEditorModule::SaveReplay()
{
    check(IsInGameThread());

    if (bShuttingDown)
    {
        return;
    }

    if (!ActiveSession.IsValid())
    {
        Notifications.Show(LOCTEXT("NoPIE", "Ter Instant Replay: start PIE before requesting a replay."));
        return;
    }

    ActiveSession->SaveReplay();
}

void FTerInstantReplayEditorModule::OnPostPIEStarted(bool bIsSimulating)
{
    check(IsInGameThread());

    if (bShuttingDown || bIsSimulating || !Settings.IsValid())
    {
        return;
    }

    StopSession();

    const FTerInstantReplaySessionConfig Config = FTerInstantReplaySessionConfig::FromSettings(*Settings.Get());

    if (DiscoveryGeneration == 0 || Config.ConfiguredFfmpegPath != DiscoveryConfiguredPath)
    {
        StartDiscovery(Config.ConfiguredFfmpegPath);
    }

    ActiveSession = MakeUnique<FTerInstantReplaySession>(Config, DiscoveryGeneration);
    ActiveSession->OnResult = [this](const FTerReplayResult& Result)
    {
        if (!bShuttingDown)
        {
            if (!Result.Output.IsEmpty() && Result.Output.EndsWith(TEXT(".mp4")))
            {
                LastClip = Result.Output;
            }
            Notifications.Show(FText::FromString(Result.Message), Result.bFailure, Result.Output);
        }
    };

    if (CachedFfmpegResult.Status == ETerInstantReplayFfmpegStatus::Available
        || CachedFfmpegResult.Status == ETerInstantReplayFfmpegStatus::Unavailable)
    {
        ActiveSession->ApplyFfmpegResult(DiscoveryGeneration, CachedFfmpegResult);
    }
}

void FTerInstantReplayEditorModule::OnPIEEnded(bool bIsSimulating)
{
    check(IsInGameThread());
    StopSession();
}

void FTerInstantReplayEditorModule::StopSession()
{
    if (ActiveSession.IsValid())
    {
        ActiveSession->Stop();
        RetiringSessions.Add(MoveTemp(ActiveSession));
    }
    RetiringSessions.RemoveAll([](const TUniquePtr<FTerInstantReplaySession>& Session)
    {
        return Session->IsFinished();
    });
}

void FTerInstantReplayEditorModule::OnSettingsChanged(UObject* ChangedObject, FPropertyChangedEvent& Event)
{
    check(IsInGameThread());

    if (bShuttingDown || ChangedObject != Settings.Get())
    {
        return;
    }

    if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerInstantReplaySettings, FfmpegPath)
        || (Event.MemberProperty && Event.MemberProperty->GetFName() == GET_MEMBER_NAME_CHECKED(UTerInstantReplaySettings, FfmpegPath)))
    {
        StartDiscovery(Settings->FfmpegPath.FilePath);
    }
}

void FTerInstantReplayEditorModule::StartDiscovery(const FString& ConfiguredPath)
{
    check(IsInGameThread());

    for (const TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>& Existing : DiscoveryJobs)
    {
        const bool bNeededByWaitingSession = ActiveSession.IsValid()
            && ActiveSession->GetState() == ETerInstantReplaySessionState::WaitingForFfmpeg
            && ActiveSession->GetDiscoveryGeneration() == Existing->Generation;

        if (!bNeededByWaitingSession)
        {
            Existing->bCancelRequested.Store(true);
        }
    }

    ++DiscoveryGeneration;
    DiscoveryConfiguredPath = ConfiguredPath;
    CachedFfmpegResult = FTerInstantReplayFfmpegResult();
    CachedFfmpegResult.Status = ETerInstantReplayFfmpegStatus::Searching;

    TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe> Job =
        MakeShared<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>();
    Job->Generation = DiscoveryGeneration;
    Job->Query.ConfiguredPath = ConfiguredPath;
    DiscoveryJobs.Add(Job);

    Job->WorkerTask = FFunctionGraphTask::CreateAndDispatchWhenReady(
        [Job]()
        {
            Job->Result = FTerInstantReplayFfmpegDiscovery::Discover(Job->Query, Job->bCancelRequested);
        },
        TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);

    Job->CompletionTask = FFunctionGraphTask::CreateAndDispatchWhenReady(
        [this, Job]()
        {
            // BeginShutdown drains this tracked callback while the module is still alive.
            if (!bShuttingDown)
            {
                OnDiscoveryComplete(Job);
            }
        },
        TStatId(), Job->WorkerTask, ENamedThreads::GameThread);
}

void FTerInstantReplayEditorModule::OnDiscoveryComplete(const TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>& Job)
{
    check(IsInGameThread());

    DiscoveryJobs.RemoveSingle(Job);

    if (Job->bCancelRequested.Load() || Job->Result.Status == ETerInstantReplayFfmpegStatus::Cancelled)
    {
        return;
    }

    const bool bLatestQuery = Job->Generation == DiscoveryGeneration;
    const bool bAppliesToSession = ActiveSession.IsValid()
        && ActiveSession->GetDiscoveryGeneration() == Job->Generation;

    if (bLatestQuery)
    {
        CachedFfmpegResult = Job->Result;
        if (!bRecoveryStarted && Settings.IsValid() && !FApp::IsUnattended() && !GIsAutomationTesting)
        {
            bRecoveryStarted = true;
            const FTerInstantReplaySessionConfig Config = FTerInstantReplaySessionConfig::FromSettings(*Settings.Get());
            const TSharedRef<FTerReplayRecoveryJob, ESPMode::ThreadSafe> Recovery = MakeShared<FTerReplayRecoveryJob, ESPMode::ThreadSafe>();
            RecoveryJob = Recovery;
            Recovery->Root = Config.SaveDirectory;
            Recovery->BufferSeconds = Config.BufferLengthSeconds;
            if (Job->Result.Status == ETerInstantReplayFfmpegStatus::Available)
            {
                Recovery->Executable = Job->Result.ExecutablePath;
            }
            Recovery->WorkerTask = FFunctionGraphTask::CreateAndDispatchWhenReady([Recovery]()
            {
                Recovery->Run();
            }, TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);
            Recovery->CompletionTask = FFunctionGraphTask::CreateAndDispatchWhenReady([this, Recovery]()
            {
                if (!bShuttingDown)
                {
                    for (const FTerReplayResult& Result : Recovery->Results)
                    {
                        if (!Result.bFailure && !Result.Output.IsEmpty())
                        {
                            LastClip = Result.Output;
                        }
                        Notifications.Show(FText::FromString(Result.Message), Result.bFailure, Result.Output);
                    }
                }
                RecoveryJob.Reset();
            }, TStatId(), Recovery->WorkerTask, ENamedThreads::GameThread);
        }
    }

    if (bAppliesToSession)
    {
        ActiveSession->ApplyFfmpegResult(Job->Generation, Job->Result);
    }

    if (!bLatestQuery && !bAppliesToSession)
    {
        return;
    }

    if (Job->Result.Status == ETerInstantReplayFfmpegStatus::Available)
    {
        UE_LOG(LogTerInstantReplay, Log, TEXT("FFmpeg ready: %s (%s)."),
            *Job->Result.ExecutablePath, *Job->Result.Version);
    }
    else
    {
        ShowFfmpegFailure(Job->Result);
    }
}

void FTerInstantReplayEditorModule::ShowFfmpegFailure(const FTerInstantReplayFfmpegResult& Result)
{
    UE_LOG(LogTerInstantReplay, Warning, TEXT("FFmpeg unavailable: %s"), *Result.FailureReason);
    Notifications.Show(FText::Format(
        LOCTEXT("FfmpegMissing", "Ter Instant Replay: FFmpeg is unavailable. {0}\nInstall: winget install Gyan.FFmpeg\nOr select ffmpeg.exe in Editor Preferences > General > Ter Instant Replay. Restart the editor after installing to refresh PATH."),
        FText::FromString(Result.FailureReason)), true);
}

void FTerInstantReplayEditorModule::BeginShutdown()
{
    check(IsInGameThread());

    if (bShuttingDown)
    {
        return;
    }

    bShuttingDown = true;
    FEditorDelegates::PostPIEStarted.Remove(PostPIEStartedHandle);
    FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
    FEditorDelegates::EndPIE.Remove(EndPIEHandle);
    PostPIEStartedHandle.Reset();
    PrePIEEndedHandle.Reset();
    EndPIEHandle.Reset();
    FCoreDelegates::OnEnginePreExit.Remove(EnginePreExitHandle);
    EnginePreExitHandle.Reset();

    if (Settings.IsValid())
    {
        Settings->OnSettingChanged().Remove(SettingsChangedHandle);
    }

    SettingsChangedHandle.Reset();
    Settings.Reset();
    StopSession();
    for (const TUniquePtr<FTerInstantReplaySession>& Session : RetiringSessions)
    {
        Session->CancelAndDrain();
    }
    RetiringSessions.Empty();
    // DLL-unload barrier only; ordinary PIE stop never waits on renderer or processes.
    FlushRenderingCommands();
    SaveConsoleCommand.Reset();
    StatusConsoleCommand.Reset();
    ManualConsoleCommand.Reset();
    ScreenshotConsoleCommand.Reset();
    ConvertConsoleCommand.Reset();

    UToolMenus::UnRegisterStartupCallback(MenuStartupHandle);
    MenuStartupHandle.Reset();
    UToolMenus::UnregisterOwner(this);

    if (bCommandsRegistered)
    {
        if (FPlayWorldCommands::GlobalPlayWorldActions.IsValid())
        {
            FPlayWorldCommands::GlobalPlayWorldActions->UnmapAction(FTerInstantReplayCommands::Get().SaveReplay);
            FPlayWorldCommands::GlobalPlayWorldActions->UnmapAction(FTerInstantReplayCommands::Get().ToggleManualRecording);
            FPlayWorldCommands::GlobalPlayWorldActions->UnmapAction(FTerInstantReplayCommands::Get().Screenshot);
        }

        FTerInstantReplayCommands::Unregister();
        bCommandsRegistered = false;
    }

    FTerInstantReplayStyle::Unregister();

    FGraphEventArray CompletionTasks;
    if (RecoveryJob)
    {
        RecoveryJob->bCancel.Store(true);
        CompletionTasks.Add(RecoveryJob->CompletionTask);
    }
    const TArray<TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe>> FinishingConversions = ConversionJobs;
    for (const TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe>& Job : FinishingConversions)
    {
        Job->bCancel.Store(true);
        CompletionTasks.Add(Job->CompletionTask);
    }

    for (const TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>& Job : DiscoveryJobs)
    {
        Job->bCancelRequested.Store(true);
        CompletionTasks.Add(Job->CompletionTask);
    }

    if (!CompletionTasks.IsEmpty())
    {
        // Final module/engine shutdown only. Process termination/waiting stays on the worker.
        // Drain GT handoffs too, so no queued function can execute after the module is gone.
        FTaskGraphInterface::Get().WaitUntilTasksComplete(CompletionTasks, ENamedThreads::GameThread);
    }

    DiscoveryJobs.Empty();
    Notifications.Shutdown();
    UE_LOG(LogTerInstantReplay, Log, TEXT("Module shutdown complete; sessions, probes, jobs and registrations released."));
}

FTerInstantReplayRegistrationState FTerInstantReplayEditorModule::GetRegistrationState() const
{
    check(IsInGameThread());

    FTerInstantReplayRegistrationState State;
    State.bSaveCommandMapped = bCommandsRegistered
        && FPlayWorldCommands::GlobalPlayWorldActions.IsValid()
        && FPlayWorldCommands::GlobalPlayWorldActions->IsActionMapped(FTerInstantReplayCommands::Get().SaveReplay);
    if (bCommandsRegistered && FPlayWorldCommands::GlobalPlayWorldActions.IsValid())
    {
        State.bManualCommandMapped = FPlayWorldCommands::GlobalPlayWorldActions->IsActionMapped(FTerInstantReplayCommands::Get().ToggleManualRecording);
        State.bScreenshotCommandMapped = FPlayWorldCommands::GlobalPlayWorldActions->IsActionMapped(FTerInstantReplayCommands::Get().Screenshot);
    }
    State.bCaptureDelegateRegistered = ActiveSession && ActiveSession->IsCaptureRegistered();
    State.bFrameDelegateRegistered = ActiveSession && ActiveSession->IsFrameDelegateRegistered();
    State.bManualRecordingRequested = ActiveSession && ActiveSession->IsManualRecording();
    State.RetiringSessionCount = RetiringSessions.Num();

    if (UToolMenus* Menus = UToolMenus::TryGet())
    {
        if (UToolMenu* Menu = Menus->FindMenu(TEXT("LevelEditor.LevelEditorToolBar.PlayToolBar")))
        {
            if (const FToolMenuSection* Section = Menu->FindSection(TEXT("Play")))
            {
                State.bToolbarRegistered = Section->FindEntry(TEXT("TerInstantReplay.SaveReplay")) != nullptr;
            }
        }
    }

    State.bConsoleCommandRegistered = SaveConsoleCommand.IsValid()
        && IConsoleManager::Get().FindConsoleObject(TEXT("TerInstantReplay.Save")) != nullptr;
    State.bPIEDelegatesRegistered = FEditorDelegates::PostPIEStarted.IsBoundToObject(this)
        && FEditorDelegates::PrePIEEnded.IsBoundToObject(this)
        && FEditorDelegates::EndPIE.IsBoundToObject(this);
    State.bSettingsDelegateRegistered = Settings.IsValid() && Settings->OnSettingChanged().IsBoundToObject(this);
    State.bExitDelegateRegistered = FCoreDelegates::OnEnginePreExit.IsBoundToObject(this);
    State.bSessionPresent = ActiveSession.IsValid();
    State.bRecordingActive = ActiveSession.IsValid() && ActiveSession->IsRecordingActive();
    State.bThrottleDelegateRegistered = ActiveSession.IsValid() && ActiveSession->IsThrottleDelegateRegistered();
    State.PendingDiscoveryJobs = DiscoveryJobs.Num();
    State.bStartupRecoveryScheduled = bRecoveryStarted;
    State.bStartupRecoveryPending = RecoveryJob.IsValid();
    State.DiscoveryGeneration = DiscoveryGeneration;
    State.FfmpegStatus = CachedFfmpegResult.Status;
    return State;
}

const FTerInstantReplayFfmpegResult& FTerInstantReplayEditorModule::GetCachedFfmpegResult() const
{
    check(IsInGameThread());
    return CachedFfmpegResult;
}

IMPLEMENT_MODULE(FTerInstantReplayEditorModule, TerInstantReplayEditor)

#undef LOCTEXT_NAMESPACE
