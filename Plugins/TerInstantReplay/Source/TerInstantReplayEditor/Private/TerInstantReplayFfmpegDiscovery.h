#pragma once

#include "CoreMinimal.h"
#include "Async/TaskGraphInterfaces.h"
#include "Templates/Atomic.h"

enum class ETerInstantReplayFfmpegStatus : uint8
{
    NotStarted,
    Searching,
    Available,
    Unavailable,
    Cancelled
};

struct FTerInstantReplayFfmpegResult
{
    ETerInstantReplayFfmpegStatus Status = ETerInstantReplayFfmpegStatus::NotStarted;
    FString ExecutablePath;
    FString Version;
    FString FailureReason;
};

struct FTerInstantReplayFfmpegQuery
{
    FString ConfiguredPath;
    TArray<FString> CandidatePaths;
    bool bUseInjectedCandidates = false;
    double CandidateTimeoutSeconds = 3.0;
    double TotalTimeoutSeconds = 10.0;
};

struct FTerInstantReplayDiscoveryJob
{
    uint64 Generation = 0;
    FTerInstantReplayFfmpegQuery Query;
    TAtomic<bool> bCancelRequested{false};
    FTerInstantReplayFfmpegResult Result;
    FGraphEventRef WorkerTask;
    FGraphEventRef CompletionTask;
};

class FTerInstantReplayFfmpegDiscovery
{
public:
    // These functions perform file/process work and must be called by a worker.
    // Discover can bypass machine-wide path discovery with an injected ordered list.
    static TArray<FString> BuildCandidatePaths(
        const FString& ConfiguredPath,
        const FString& PathEnvironment,
        const FString& LocalAppData);

    static FTerInstantReplayFfmpegResult Discover(
        const FTerInstantReplayFfmpegQuery& Query,
        const TAtomic<bool>& bCancelRequested);
};
