#pragma once

#include "CoreMinimal.h"
#include "Templates/Atomic.h"

// Win64 worker-only process owner. Overlapped pipe writes can be cancelled even if FFmpeg stops reading.
class FTerReplayProcess
{
public:
    ~FTerReplayProcess();
    bool Start(const FString& Executable, const FString& Arguments, const FString& Log, bool bStdin);
    bool Write(const uint8* Data, int32 Size, const TAtomic<bool>& Stop);
    bool IsRunning() const;
    uint32 GetProcessId() const;
    bool Finish(const TAtomic<bool>& Cancel, double TimeoutSeconds);
    void Kill();

private:
    void* Process = nullptr;
    void* Input = nullptr;
};

namespace TerInstantReplayProcessPrivate
{
    bool ReadShared(const FString& Path, TArray<uint8>& Bytes);
    bool CopyShared(const FString& Source, const FString& Destination);
}
