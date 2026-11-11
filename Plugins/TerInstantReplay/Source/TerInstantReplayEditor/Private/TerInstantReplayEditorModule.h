#pragma once

#include "CoreMinimal.h"
#include "TerInstantReplayFfmpegDiscovery.h"
#include "TerInstantReplayNotifications.h"
#include "TerInstantReplaySession.h"
#include "TerInstantReplayConversion.h"
#include "TerInstantReplayRecovery.h"
#include "Modules/ModuleInterface.h"

class FAutoConsoleCommand;
class UTerInstantReplaySettings;
struct FPropertyChangedEvent;

struct FTerInstantReplayRegistrationState
{
    bool bSaveCommandMapped = false;
    bool bManualCommandMapped = false;
    bool bScreenshotCommandMapped = false;
    bool bCaptureDelegateRegistered = false;
    bool bFrameDelegateRegistered = false;
    bool bManualRecordingRequested = false;
    int32 RetiringSessionCount = 0;
    bool bToolbarRegistered = false;
    bool bConsoleCommandRegistered = false;
    bool bPIEDelegatesRegistered = false;
    bool bSettingsDelegateRegistered = false;
    bool bExitDelegateRegistered = false;
    bool bSessionPresent = false;
    bool bRecordingActive = false;
    bool bThrottleDelegateRegistered = false;
    int32 PendingDiscoveryJobs = 0;
    bool bStartupRecoveryScheduled = false;
    bool bStartupRecoveryPending = false;
    uint64 DiscoveryGeneration = 0;
    ETerInstantReplayFfmpegStatus FfmpegStatus = ETerInstantReplayFfmpegStatus::NotStarted;
};

class FTerInstantReplayEditorModule : public IModuleInterface
{
public:
    virtual ~FTerInstantReplayEditorModule() override;

    virtual void StartupModule() override;
    virtual void ShutdownModule() override;
    virtual bool SupportsDynamicReloading() override;

    // Query only: does not load modules, create a session, register work or run a probe.
    FTerInstantReplayRegistrationState GetRegistrationState() const;
    const FTerInstantReplayFfmpegResult& GetCachedFfmpegResult() const;

private:
    void RegisterMenus();
    void SaveReplay();
    void ToggleManualRecording();
    void Screenshot();
    void Convert(const TArray<FString>& Arguments);
    void ConvertFile(const FString& Format, const FString& File);
    void OnPostPIEStarted(bool bIsSimulating);
    void OnPIEEnded(bool bIsSimulating);
    void StopSession();
    void OnSettingsChanged(UObject* ChangedObject, FPropertyChangedEvent& Event);
    void StartDiscovery(const FString& ConfiguredPath);
    void OnDiscoveryComplete(const TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>& Job);
    void ShowFfmpegFailure(const FTerInstantReplayFfmpegResult& Result);
    void BeginShutdown();

    bool bShuttingDown = false;
    bool bCommandsRegistered = false;
    bool bRecoveryStarted = false;
    TSharedPtr<FTerReplayRecoveryJob, ESPMode::ThreadSafe> RecoveryJob;
    uint64 DiscoveryGeneration = 0;
    FString DiscoveryConfiguredPath;
    FTerInstantReplayFfmpegResult CachedFfmpegResult;
    TArray<TSharedRef<FTerInstantReplayDiscoveryJob, ESPMode::ThreadSafe>> DiscoveryJobs;
    TUniquePtr<FTerInstantReplaySession> ActiveSession;
    TArray<TUniquePtr<FTerInstantReplaySession>> RetiringSessions;
    TUniquePtr<FAutoConsoleCommand> StatusConsoleCommand;
    TUniquePtr<FAutoConsoleCommand> ManualConsoleCommand;
    TUniquePtr<FAutoConsoleCommand> ScreenshotConsoleCommand;
    TUniquePtr<FAutoConsoleCommand> ConvertConsoleCommand;
    TArray<TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe>> ConversionJobs;
    FString LastClip;
    TWeakObjectPtr<UTerInstantReplaySettings> Settings;
    FTerInstantReplayNotifications Notifications;
    TUniquePtr<FAutoConsoleCommand> SaveConsoleCommand;
    FDelegateHandle MenuStartupHandle;
    FDelegateHandle PostPIEStartedHandle;
    FDelegateHandle PrePIEEndedHandle;
    FDelegateHandle EndPIEHandle;
    FDelegateHandle SettingsChangedHandle;
    FDelegateHandle EnginePreExitHandle;
};
