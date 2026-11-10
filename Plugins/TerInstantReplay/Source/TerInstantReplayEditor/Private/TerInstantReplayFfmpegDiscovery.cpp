#include "TerInstantReplayFfmpegDiscovery.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace TerInstantReplayFfmpegDiscoveryPrivate
{
    FString ExpandEnvironment(const FString& Input)
    {
        FString Result;
        int32 Position = 0;

        while (Position < Input.Len())
        {
            if (Input[Position] != TEXT('%'))
            {
                Result.AppendChar(Input[Position++]);
                continue;
            }

            const int32 End = Input.Find(TEXT("%"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Position + 1);

            if (End == INDEX_NONE)
            {
                Result += Input.Mid(Position);
                break;
            }

            const FString Name = Input.Mid(Position + 1, End - Position - 1);
            const FString Value = FPlatformMisc::GetEnvironmentVariable(*Name);
            Result += Value.IsEmpty() ? Input.Mid(Position, End - Position + 1) : Value;
            Position = End + 1;
        }

        return Result;
    }

    void AddCandidate(TArray<FString>& Candidates, FString Path)
    {
        Path = ExpandEnvironment(Path.TrimStartAndEnd().TrimQuotes());

        if (Path.IsEmpty())
        {
            return;
        }

        Path = FPaths::ConvertRelativePathToFull(Path);
        FPaths::NormalizeFilename(Path);

        if (!Candidates.ContainsByPredicate([&Path](const FString& Existing)
        {
            return Existing.Equals(Path, ESearchCase::IgnoreCase);
        }))
        {
            Candidates.Add(MoveTemp(Path));
        }
    }

    void DrainOutput(void* Pipe, FString& Output)
    {
        const FString Chunk = FPlatformProcess::ReadPipe(Pipe);
        constexpr int32 MaximumOutputCharacters = 16384;

        if (Output.Len() < MaximumOutputCharacters)
        {
            Output += Chunk.Left(MaximumOutputCharacters - Output.Len());
        }
    }

    bool ProbeCandidate(
        const FString& Candidate,
        const FTerInstantReplayFfmpegQuery& Query,
        const TAtomic<bool>& bCancelRequested,
        double TotalDeadline,
        FTerInstantReplayFfmpegResult& Result)
    {
        void* ReadPipe = nullptr;
        void* WritePipe = nullptr;

        if (!FPlatformProcess::CreatePipe(ReadPipe, WritePipe))
        {
            Result.FailureReason = TEXT("Could not create the ffmpeg version output pipe.");
            return false;
        }

        ON_SCOPE_EXIT
        {
            FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
        };

        FProcHandle Process = FPlatformProcess::CreateProc(
            *Candidate, TEXT("-version"), false, true, true,
            nullptr, 0, nullptr, WritePipe, nullptr, WritePipe);

        FPlatformProcess::ClosePipe(nullptr, WritePipe);
        WritePipe = nullptr;

        if (!Process.IsValid())
        {
            Result.FailureReason = FString::Printf(TEXT("Could not launch: %s"), *Candidate);
            return false;
        }

        ON_SCOPE_EXIT
        {
            FPlatformProcess::CloseProc(Process);
        };

        const double Deadline = FMath::Min(
            TotalDeadline,
            FPlatformTime::Seconds() + FMath::Max(0.1, Query.CandidateTimeoutSeconds));
        FString Output;

        while (FPlatformProcess::IsProcRunning(Process))
        {
            DrainOutput(ReadPipe, Output);

            if (bCancelRequested.Load() || FPlatformTime::Seconds() >= Deadline)
            {
                FPlatformProcess::TerminateProc(Process, true);
                FPlatformProcess::WaitForProc(Process);

                Result.Status = bCancelRequested.Load()
                    ? ETerInstantReplayFfmpegStatus::Cancelled
                    : ETerInstantReplayFfmpegStatus::Unavailable;
                Result.FailureReason = bCancelRequested.Load()
                    ? TEXT("FFmpeg discovery was cancelled.")
                    : FString::Printf(TEXT("FFmpeg version probe timed out: %s"), *Candidate);
                return false;
            }

            FPlatformProcess::Sleep(0.01f);
        }

        DrainOutput(ReadPipe, Output);
        int32 ReturnCode = -1;
        FPlatformProcess::GetProcReturnCode(Process, &ReturnCode);

        TArray<FString> Lines;
        Output.ParseIntoArrayLines(Lines);

        const FString* VersionLine = Lines.FindByPredicate([](const FString& Line)
        {
            return Line.StartsWith(TEXT("ffmpeg version "), ESearchCase::IgnoreCase);
        });

        if (ReturnCode != 0 || VersionLine == nullptr)
        {
            Result.FailureReason = FString::Printf(
                TEXT("Version check failed (exit %d): %s. %s"),
                ReturnCode, *Candidate, *Output.Left(256));
            return false;
        }

        Result.Status = ETerInstantReplayFfmpegStatus::Available;
        Result.ExecutablePath = Candidate;
        Result.Version = *VersionLine;
        Result.FailureReason.Reset();
        return true;
    }
}

TArray<FString> FTerInstantReplayFfmpegDiscovery::BuildCandidatePaths(
    const FString& ConfiguredPath,
    const FString& PathEnvironment,
    const FString& LocalAppData)
{
    using namespace TerInstantReplayFfmpegDiscoveryPrivate;

    TArray<FString> Candidates;
    AddCandidate(Candidates, ConfiguredPath);

    TArray<FString> PathDirectories;
    PathEnvironment.ParseIntoArray(PathDirectories, TEXT(";"), true);

    for (const FString& Directory : PathDirectories)
    {
        const FString CleanDirectory = Directory.TrimStartAndEnd().TrimQuotes();

        if (!CleanDirectory.IsEmpty())
        {
            AddCandidate(Candidates, FPaths::Combine(CleanDirectory, TEXT("ffmpeg.exe")));
        }
    }

    if (!LocalAppData.IsEmpty())
    {
        const FString WingetRoot = FPaths::Combine(LocalAppData, TEXT("Microsoft/WinGet"));
        AddCandidate(Candidates, FPaths::Combine(WingetRoot, TEXT("Links/ffmpeg.exe")));

        const FString PackagesRoot = FPaths::Combine(WingetRoot, TEXT("Packages"));
        TArray<FString> Packages;
        IFileManager::Get().FindFiles(Packages, *FPaths::Combine(PackagesRoot, TEXT("Gyan.FFmpeg*")), false, true);
        Packages.Sort();

        for (const FString& Package : Packages)
        {
            const FString PackageRoot = FPaths::Combine(PackagesRoot, Package);
            TArray<FString> Versions;
            IFileManager::Get().FindFiles(Versions, *FPaths::Combine(PackageRoot, TEXT("*")), false, true);
            Versions.Sort();

            for (const FString& Version : Versions)
            {
                AddCandidate(Candidates, FPaths::Combine(PackageRoot, Version, TEXT("bin/ffmpeg.exe")));
            }
        }

        AddCandidate(Candidates, FPaths::Combine(LocalAppData, TEXT("Programs/ffmpeg/bin/ffmpeg.exe")));
    }

    const FString ProgramFiles = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles"));

    if (!ProgramFiles.IsEmpty())
    {
        AddCandidate(Candidates, FPaths::Combine(ProgramFiles, TEXT("ffmpeg/bin/ffmpeg.exe")));
    }

    const FString SystemDrive = FPlatformMisc::GetEnvironmentVariable(TEXT("SystemDrive"));

    if (!SystemDrive.IsEmpty())
    {
        AddCandidate(Candidates, FPaths::Combine(SystemDrive + TEXT("/"), TEXT("ffmpeg/bin/ffmpeg.exe")));
    }

    return Candidates;
}

FTerInstantReplayFfmpegResult FTerInstantReplayFfmpegDiscovery::Discover(
    const FTerInstantReplayFfmpegQuery& Query,
    const TAtomic<bool>& bCancelRequested)
{
    using namespace TerInstantReplayFfmpegDiscoveryPrivate;

    check(!IsInGameThread());

    FTerInstantReplayFfmpegResult Result;
    Result.Status = ETerInstantReplayFfmpegStatus::Unavailable;
    Result.FailureReason = TEXT("No ffmpeg.exe was found in the configured path, PATH, or common installations.");

    const double TotalDeadline = FPlatformTime::Seconds() + FMath::Max(0.1, Query.TotalTimeoutSeconds);
    const TArray<FString> Candidates = Query.bUseInjectedCandidates
        ? Query.CandidatePaths
        : BuildCandidatePaths(
            Query.ConfiguredPath,
            FPlatformMisc::GetEnvironmentVariable(TEXT("PATH")),
            FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA")));

    for (const FString& Candidate : Candidates)
    {
        if (bCancelRequested.Load())
        {
            Result.Status = ETerInstantReplayFfmpegStatus::Cancelled;
            Result.FailureReason = TEXT("FFmpeg discovery was cancelled.");
            return Result;
        }

        if (FPlatformTime::Seconds() >= TotalDeadline)
        {
            Result.FailureReason += TEXT(" Discovery exceeded its total time limit.");
            break;
        }

        if (IFileManager::Get().FileExists(*Candidate)
            && ProbeCandidate(Candidate, Query, bCancelRequested, TotalDeadline, Result))
        {
            return Result;
        }
    }

    if (bCancelRequested.Load())
    {
        Result.Status = ETerInstantReplayFfmpegStatus::Cancelled;
        Result.FailureReason = TEXT("FFmpeg discovery was cancelled.");
    }

    return Result;
}
