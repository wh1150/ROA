#pragma once

#include "CoreMinimal.h"
#include "Async/TaskGraphInterfaces.h"
#include "TerInstantReplayPipeline.h"

struct FTerReplayBufferMarker
{
    int32 Version = 2;
    uint32 EditorPID = 0;
    FString EditorStart;
    uint32 WriterPID = 0;
    FString WriterStart;
    bool bWriterPending = true;
    int32 SegmentCount = 0;
    int32 Attempts = 0;
    FString Map;
    FString StartedAt;
    FString Encoder;
    FString EngineVersion;
    FString PluginVersion;
};

enum class ETerReplayRecoveryAction : uint8
{
    Preserve,
    Remove,
    Recover
};

// Worker-only nonblocking OS ownership. Abandoned mutexes are reclaimable after process death.
class FTerReplayBufferClaim
{
public:
    explicit FTerReplayBufferClaim(const FString& Directory);
    ~FTerReplayBufferClaim();
    bool IsOwned() const;
    FTerReplayBufferClaim(const FTerReplayBufferClaim&) = delete;
    FTerReplayBufferClaim& operator=(const FTerReplayBufferClaim&) = delete;

private:
    void* Handle = nullptr;
    bool bOwned = false;
};

namespace TerInstantReplayRecoveryPrivate
{
    using FProcessAlive = TFunction<bool(uint32, const FString&)>;

    FString ProcessStart(uint32 PID);
    bool ProcessAlive(uint32 PID, const FString& Start);
    bool ReadMarker(const FString& Directory, FTerReplayBufferMarker& Marker);
    bool WriteMarker(const FString& Directory, const FTerReplayBufferMarker& Marker);
    bool MarkNormal(const FString& Directory);

    // Pure decision seam. Unknown ownership/writer identity is preserved by the IO layer.
    ETerReplayRecoveryAction Decide(int32 Version, bool bEditorAlive, bool bWriterAlive,
        bool bNormal, int32 CompletedSegments, bool bFfmpegAvailable, bool bExpired);

    // Same claim and policy as startup, but never exports or removes an unrecovered v2 crash.
    void CleanAbandonedBuffers(const FString& BufferRoot);
}

struct FTerReplayRecoveryJob
{
    FString Root;
    FString Executable;
    int32 BufferSeconds = 30;
    TerInstantReplayRecoveryPrivate::FProcessAlive IsAlive;
    TAtomic<bool> bCancel
    {
        false
    };
    TArray<FTerReplayResult> Results;
    FGraphEventRef WorkerTask;
    FGraphEventRef CompletionTask;

    // Callable with only output root, executable and length; no PIE/module/editor PID required.
    void Run();
};
