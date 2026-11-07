#include "TerInstantReplayConversion.h"

#include "HAL/FileManager.h"
#include "TerInstantReplayProcess.h"

FString TerInstantReplayConversionPrivate::Arguments(const FString& Format, const FString& Input, const FString& Output)
{
    const FString QuotedInput = TEXT("\"") + Input.Replace(TEXT("\""), TEXT("")) + TEXT("\"");
    const FString QuotedOutput = TEXT("\"") + Output.Replace(TEXT("\""), TEXT("")) + TEXT("\"");
    if (Format == TEXT("gif"))
    {
        return TEXT("-hide_banner -loglevel warning -n -sseof -10 -i ") + QuotedInput
            + TEXT(" -an -filter_complex \"[0:v]fps=15,scale=640:-2:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse\" -loop 0 ") + QuotedOutput;
    }
    if (Format == TEXT("webm"))
    {
        return TEXT("-hide_banner -loglevel warning -n -i ") + QuotedInput
            + TEXT(" -an -c:v libvpx-vp9 -b:v 2M -deadline realtime -cpu-used 8 ") + QuotedOutput;
    }
    return FString();
}

void FTerReplayConversionJob::Run()
{
    const FString Args = TerInstantReplayConversionPrivate::Arguments(Format, Input, Output);
    const bool bExisted = IFileManager::Get().FileExists(*Output);
    bool bOK = !bExisted && !Args.IsEmpty() && IFileManager::Get().FileExists(*Input) && !bCancel.Load();
    if (bOK)
    {
        FTerReplayProcess Process;
        bOK = Process.Start(Executable, Args, Output + TEXT(".log"), false) && Process.Finish(bCancel, 300);
    }
    if (!bOK && !bExisted)
    {
        IFileManager::Get().Delete(*Output);
    }
    Result =
    {
        bOK ? TEXT("Conversion complete")
        : TEXT("Conversion failed. Check the input file and FFmpeg codec/filter support; see the output .log."),
        bOK ? Output : FString(), !bOK
    };
}
