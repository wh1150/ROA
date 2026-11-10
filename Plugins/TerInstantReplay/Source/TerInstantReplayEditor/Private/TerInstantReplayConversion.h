#pragma once

#include "CoreMinimal.h"
#include "Async/TaskGraphInterfaces.h"
#include "TerInstantReplayPipeline.h"

namespace TerInstantReplayConversionPrivate
{
    FString Arguments(const FString& Format, const FString& Input, const FString& Output);
}

struct FTerReplayConversionJob
{
    FString Executable;
    FString Format;
    FString Input;
    FString Output;
    FTerReplayResult Result;
    TAtomic<bool> bCancel
    {
        false
    };
    FGraphEventRef WorkerTask;
    FGraphEventRef CompletionTask;

    void Run();
};
