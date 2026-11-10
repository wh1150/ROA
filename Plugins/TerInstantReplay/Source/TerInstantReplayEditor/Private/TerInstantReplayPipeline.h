#pragma once

#include "CoreMinimal.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/CriticalSection.h"
#include "Templates/Atomic.h"

struct FTerInstantReplaySessionConfig;

struct FTerReplaySegment
{
    FString File;
    double Start = 0;
    double End = 0;
};

struct FTerReplayMetadata
{
    FString Map;
    FString ProjectDirectory;
    FString SavedAt;
    FString Encoder;
    double PIESeconds = 0;
    double Duration = 0;
    double CaptureFPS = 0;
    int64 Repeats = 0;
    int64 Drops = 0;
    bool bHasPawn = false;
    FVector Location = FVector::ZeroVector;
    FRotator Rotation = FRotator::ZeroRotator;
};

// Pure policy/formatting seams: no PIE, process or file access.
namespace TerInstantReplayPipelinePrivate
{
    void RemoveOwnedBuffer(const FString& Directory, int32 Count);
    TArray<FString> EncoderOrder(bool bHardware);
    FString RecordingArguments(const FTerInstantReplaySessionConfig& Config, const FString& Encoder, const FString& Directory);
    FString ManualArguments(const FTerInstantReplaySessionConfig& Config, const FString& Encoder, const FString& Output);
    int64 ManualFrameCount(double Start, double End, int32 FPS);
    double ManualFinalizeTimeout(double RecordingSeconds);
    FString ConcatArguments(const FString& List, const FString& Output);
    int64 FramesDue(double Elapsed, int32 FPS, int64 Written);
    TArray<FTerReplaySegment> SelectSegments(const FString& CSV, double Cutoff, double Length);
    bool CanQueueSave(int32 Outstanding);
    FString OutputName(const FString& Map, const FDateTime& Time, const FGuid& Id, const FString& Extension);
    FString SerializeMetadata(const FTerReplayMetadata& Data, const FString& GitCommit);
}

struct FTerReplaySaveRequest
{
    double Cutoff = 0;
    FTerReplayMetadata Metadata;
    FString Output;
};

struct FTerReplayResult
{
    FString Message;
    FString Output;
    bool bFailure = false;
};

// Only value data crosses threads. Render callback and worker never touch a session/UObject/Slate.
struct FTerReplayPipeline : public TSharedFromThis<FTerReplayPipeline, ESPMode::ThreadSafe>
{
    explicit FTerReplayPipeline(const FTerInstantReplaySessionConfig& InConfig, const FString& InExecutable, const FGuid& SessionId);
    ~FTerReplayPipeline();

    void Run();
    bool QueueSave(FTerReplaySaveRequest Request);
    void BeginManual(FTerReplaySaveRequest Request);
    void EndManual();
    void Publish(const uint8* Pixels, int32 PitchPixels);
    void Report(FTerReplayResult Result);

    FIntPoint Resolution;
    int32 FPS;
    int32 Bitrate;
    int32 BufferSeconds;
    bool bHardware;
    FString Executable;
    FString Directory;
    FString Map;
    FString SessionStartedAt;
    TAtomic<bool> bStop
    {
        false
    };
    TAtomic<bool> bCancel
    {
        false
    };
    TAtomic<bool> bFailed
    {
        false
    };
    TAtomic<bool> bStarted
    {
        false
    };
    TAtomic<bool> bAcceptFrames
    {
        false
    };
    TAtomic<bool> bDone
    {
        false
    };
    TAtomic<int64> Captured
    {
        0
    };
    TAtomic<int64> Repeated
    {
        0
    };
    TAtomic<int64> Dropped
    {
        0
    };
    TAtomic<double> StartSeconds
    {
        0
    };
    bool bManualRequested = false;
    bool bManualPending = false;
    double ManualStopSeconds = 0;
    FTerReplaySaveRequest ManualRequest;
    TAtomic<bool> bManualActive
    {
        false
    };
    TAtomic<bool> bManualFailed
    {
        false
    };
    FCriticalSection Mutex;
    TArray<uint8> Frames[4];
    int32 FrameState[4] =
    {
        0, 0, 0, 0
    };
    int32 Latest = INDEX_NONE;
    FString Encoder;
    int32 SegmentCount = 0;
    int64 BufferBytes = 0;
    TArray<FTerReplaySaveRequest> Saves;
    int32 OutstandingSaves = 0;
    TArray<FTerReplayResult> Results;
    FGraphEventRef WorkerTask;
    FGraphEventRef CompletionTask;
    FGraphEventRef SaveTask;
    FGraphEventArray SaveTasks;
    bool bSaveWorkerRunning = false;
    void CleanBufferFiles();

private:
    void Save(const FTerReplaySaveRequest& Request);
};
